#include "Benchmark.h"
#include "diagnostics/Heap.h"
#include <smartpointers/ShrdPtr.h>
#include <smartpointers/UnqPtr.h>
#include <smartpointers/containers/ArraySequence.h>
#include <smartpointers/containers/ListSequence.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <numeric>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace {
    using Count = std::uint64_t;
    using Clock = std::chrono::steady_clock;

    struct Sample {
        double ns;
        std::size_t extraBytes;
        std::size_t allocations;
        Count checksum = 0;
    };

    void Observe(const void* address) {
        asm volatile("" : : "g"(address) : "memory");
    }

    void Require(bool condition) {
        if (!condition) throw std::runtime_error("Unexpected benchmark result");
    }

    Count SumTo(int n) {
        return n > 0 ? Count(n) * (n - 1) / 2 : 0;
    }

    template <class Action>
    Sample Time(Action action) {
        const auto before = Heap::GetStats();
        Heap::ResetPeak();
        const auto start = Clock::now();
        action();
        const auto end = Clock::now();
        const auto after = Heap::GetStats();
        return {std::chrono::duration<double, std::nano>(end - start).count(),
                after.peakBytes - before.bytes, after.allocations - before.allocations};
    }

    using Unique = UnqPtr<int>;
    template <class T> using StdUniqueFor = std::unique_ptr<T>;
    using StdUnique = std::unique_ptr<int>;
    using Shared = ShrdPtr<int>;
    using StdShared = std::shared_ptr<int>;

    template <class P>
    P MakeOwner(int value) {
        if constexpr (std::is_same_v<P, Shared>) return Shared(Unique::Make(value));
        else if constexpr (std::is_same_v<P, StdShared>) return std::make_shared<int>(value);
        else if constexpr (std::is_same_v<P, Unique>) return Unique::Make(value);
        else return std::make_unique<int>(value);
    }

    template <class T> auto Get(const UnqPtr<T>& ptr) { return ptr.Get(); }
    template <class T> T* Get(const ShrdPtr<T>& ptr) { return ptr.Get(); }
    template <class P> auto Get(const P& ptr) { return ptr.get(); }

    template <class T> void Reset(UnqPtr<T>& ptr) { ptr.Reset(); }
    template <class T> void Reset(ShrdPtr<T>& ptr) { ptr.Reset(); }
    template <class P> void Reset(P& ptr) { ptr.reset(); }

    template <class T> void Swap(UnqPtr<T>& a, UnqPtr<T>& b) { a.Swap(b); }
    template <class T> void Swap(ShrdPtr<T>& a, ShrdPtr<T>& b) { a.Swap(b); }
    template <class P> void Swap(P& a, P& b) { a.swap(b); }

    template <class T> auto Release(UnqPtr<T>& ptr) { return ptr.Release(); }
    template <class P> auto Release(P& ptr) { return ptr.release(); }

    template <class T> std::size_t Owners(const ShrdPtr<T>& ptr) { return ptr.UseCount(); }
    template <class T> std::size_t Owners(const std::shared_ptr<T>& ptr) { return ptr.use_count(); }

    enum class OwnerOp { write, move, move_replace, swap, release, reset, reset_with_copy,
                         replace, copy, copy_replace, count, empty_access };

    template <OwnerOp op, class P>
    Sample PointerOperation(int n) {
        std::vector<P> from(n);
        if constexpr (op != OwnerOp::empty_access)
            for (int i = 0; i < n; ++i) from[i] = MakeOwner<P>(i);
        std::vector<P> to;
        constexpr bool useTarget = op == OwnerOp::move || op == OwnerOp::move_replace ||
            op == OwnerOp::swap || op == OwnerOp::copy || op == OwnerOp::copy_replace ||
            op == OwnerOp::reset_with_copy;
        if constexpr (useTarget) to.resize(n);
        if constexpr (op == OwnerOp::swap || op == OwnerOp::move_replace || op == OwnerOp::copy_replace)
            for (int i = 0; i < n; ++i) to[i] = MakeOwner<P>(i + 1);
        if constexpr (op == OwnerOp::reset_with_copy)
            for (int i = 0; i < n; ++i) to[i] = from[i];
        std::vector<decltype(Get(from[0]))> detached(op == OwnerOp::release ? n : 0);
        std::vector<std::unique_ptr<int>> released(op == OwnerOp::release ? n : 0);
        Count checkedOwners = 0;
        Observe(from.data());
        if constexpr (useTarget) Observe(to.data());
        auto sample = Time([&] {
            for (int i = 0; i < n; ++i) {
                if constexpr (op == OwnerOp::write) *from[i] += 1;
                if constexpr (op == OwnerOp::move || op == OwnerOp::move_replace) to[i] = std::move(from[i]);
                if constexpr (op == OwnerOp::swap) Swap(from[i], to[i]);
                if constexpr (op == OwnerOp::release) detached[i] = Release(from[i]);
                if constexpr (op == OwnerOp::reset || op == OwnerOp::reset_with_copy) Reset(from[i]);
                if constexpr (op == OwnerOp::replace) from[i] = MakeOwner<P>(i + 1);
                if constexpr (op == OwnerOp::copy || op == OwnerOp::copy_replace) to[i] = from[i];
                if constexpr (op == OwnerOp::count) checkedOwners += Owners(from[i]);
                if constexpr (op == OwnerOp::empty_access) {
                    try { Observe(&*from[i]); }
                    catch (const std::logic_error&) { ++checkedOwners; }
                }
            }
            Observe(from.data());
            if constexpr (useTarget) Observe(to.data());
            if constexpr (op == OwnerOp::release) Observe(detached.data());
            if constexpr (op == OwnerOp::count || op == OwnerOp::empty_access) Observe(&checkedOwners);
        });
        if constexpr (op == OwnerOp::release) {
            for (int i = 0; i < n; ++i) released[i].reset(detached[i]);
        }
        for (int i = 0; i < n; ++i) {
            if constexpr (useTarget) {
                Require(to[i] && *to[i] == i);
                sample.checksum += *to[i];
            }
            if constexpr (op == OwnerOp::move || op == OwnerOp::move_replace ||
                          op == OwnerOp::reset || op == OwnerOp::reset_with_copy) Require(!from[i]);
            if constexpr (op == OwnerOp::write || op == OwnerOp::replace || op == OwnerOp::swap) {
                Require(from[i] && *from[i] == i + 1);
                sample.checksum += *from[i];
            }
            if constexpr (op == OwnerOp::copy || op == OwnerOp::copy_replace)
                Require(Get(from[i]) == Get(to[i]) && Owners(from[i]) == 2);
            if constexpr (op == OwnerOp::reset_with_copy) Require(Owners(to[i]) == 1);
            if constexpr (op == OwnerOp::release) {
                Require(!from[i] && released[i] && *released[i] == i);
                sample.checksum += *released[i];
            }
        }
        if constexpr (op == OwnerOp::count || op == OwnerOp::empty_access) {
            Require(checkedOwners == Count(n));
            sample.checksum = checkedOwners;
        }
        return sample;
    }

    template <class From, class To, class Make>
    Sample ConvertOwners(int n, Make make) {
        std::vector<From> from(n);
        std::vector<To> to(n);
        for (int i = 0; i < n; ++i) from[i] = make(i);
        Observe(from.data());
        auto sample = Time([&] {
            for (int i = 0; i < n; ++i) to[i] = To(std::move(from[i]));
            Observe(to.data());
        });
        for (int i = 0; i < n; ++i) {
            Require(!from[i] && to[i] && *to[i] == i);
            sample.checksum += *to[i];
        }
        return sample;
    }

    template <class From, class To>
    Sample Promote(int n) {
        return ConvertOwners<From, To>(n, MakeOwner<From>);
    }

    struct OffsetBase { virtual ~OffsetBase() = default; int padding = 0; };
    struct Base { virtual ~Base() = default; int value = 0; };
    struct Derived : OffsetBase, Base { explicit Derived(int i) { value = i; } };

    template <template <class> class Pointer, bool copy = false>
    Sample Upcast(int n) {
        std::vector<Pointer<Derived>> derived(n);
        std::vector<Pointer<Base>> base(n);
        for (int i = 0; i < n; ++i) {
            if constexpr (std::is_same_v<Pointer<Derived>, ShrdPtr<Derived>>)
                derived[i] = ShrdPtr<Derived>(UnqPtr<Derived>::Make(i));
            else if constexpr (std::is_same_v<Pointer<Derived>, std::shared_ptr<Derived>>)
                derived[i] = std::make_shared<Derived>(i);
            else if constexpr (std::is_same_v<Pointer<Derived>, UnqPtr<Derived>>)
                derived[i] = UnqPtr<Derived>::Make(i);
            else derived[i] = std::make_unique<Derived>(i);
        }
        Observe(derived.data());
        auto sample = Time([&] {
            for (int i = 0; i < n; ++i) {
                if constexpr (copy) base[i] = derived[i];
                else base[i] = std::move(derived[i]);
            }
            Observe(base.data());
        });
        for (int i = 0; i < n; ++i) {
            Require(base[i] && base[i]->value == i);
            if constexpr (copy) {
                Require(Get(base[i]) == static_cast<Base*>(Get(derived[i])) && Owners(base[i]) == 2);
            } else Require(!derived[i]);
            sample.checksum += base[i]->value;
        }
        return sample;
    }

    using Array = UnqPtr<int[]>;
    using StdArray = std::unique_ptr<int[]>;
    using Vector = std::vector<int>;

    template <class P>
    P MakeArray(int n) {
        if constexpr (std::is_same_v<P, Array>) return Array::MakeArray(n);
        else if constexpr (std::is_same_v<P, StdArray>) return std::make_unique<int[]>(n);
        else return P(n);
    }

    template <class P> auto Buffer(const P& array) { return Get(array); }
    const int* Buffer(const Vector& array) { return array.data(); }

    enum class ArrayOp { allocate, read, write, bounds, move, swap, release, reset, replace };

    template <ArrayOp op, class P>
    Sample ArrayOperation(int n) {
        P array;
        P other;
        if constexpr (op != ArrayOp::allocate) {
            array = MakeArray<P>(n);
            for (int i = 0; i < n; ++i) array[i] = i;
        }
        if constexpr (op == ArrayOp::swap) {
            other = MakeArray<P>(n);
            for (int i = 0; i < n; ++i) other[i] = i + 1;
        }
        int* detached = nullptr;
        Count sum = 0;
        Observe(&array);
        auto sample = Time([&] {
            if constexpr (op == ArrayOp::allocate || op == ArrayOp::replace) array = MakeArray<P>(n);
            if constexpr (op == ArrayOp::read)
                for (int i = 0; i < n; ++i) sum += array[i];
            if constexpr (op == ArrayOp::write)
                for (int i = 0; i < n; ++i) array[i] += 1;
            if constexpr (op == ArrayOp::bounds) {
                try {
                    if constexpr (std::is_same_v<P, Vector>) Observe(&array.at(n));
                    else Observe(&array[n]);
                } catch (const std::out_of_range&) { sum = 1; }
            }
            if constexpr (op == ArrayOp::move) other = std::move(array);
            if constexpr (op == ArrayOp::swap) Swap(other, array);
            if constexpr (op == ArrayOp::release) detached = Release(array);
            if constexpr (op == ArrayOp::reset) Reset(array);
            Observe(Buffer(array));
            if constexpr (op == ArrayOp::move || op == ArrayOp::swap) Observe(Buffer(other));
            if constexpr (op == ArrayOp::read) Observe(&sum);
        });
        if constexpr (op == ArrayOp::allocate || op == ArrayOp::replace || op == ArrayOp::write) {
            for (int i = 0; i < n; ++i) {
                Require(array[i] == (op == ArrayOp::write ? i + 1 : 0));
                sum += array[i];
            }
        }
        if constexpr (op == ArrayOp::move) {
            Require(!array && other && other[n - 1] == n - 1);
            sum = other[n - 1];
        }
        if constexpr (op == ArrayOp::swap) {
            Require(array && other && array[n - 1] == n && other[n - 1] == n - 1);
            sum = array[n - 1] + other[n - 1];
        }
        if constexpr (op == ArrayOp::release) {
            std::unique_ptr<int[]> cleanup(detached);
            Require(!array && detached && detached[n - 1] == n - 1);
            sum = detached[n - 1];
        }
        if constexpr (op == ArrayOp::reset) Require(!array);
        if constexpr (op == ArrayOp::read) Require(sum == SumTo(n));
        if constexpr (op == ArrayOp::bounds) Require(sum == 1);
        sample.checksum = sum;
        return sample;
    }

    template <class ArrayType>
    Sample ResizeArray(int n) {
        ArrayType array(n);
        for (int i = 0; i < n; ++i) array[i] = i;
        auto sample = Time([&] {
            if constexpr (std::is_same_v<ArrayType, Vector>) array.resize(2 * n);
            else array.Resize(2 * n);
            Observe(&array);
        });
        if constexpr (std::is_same_v<ArrayType, Vector>) Require(array.size() == std::size_t(2 * n));
        else Require(array.GetSize() == 2 * n);
        for (int i = 0; i < n; ++i) {
            Require(array[i] == i && array[n + i] == 0);
            sample.checksum += array[i];
        }
        return sample;
    }

    using MA = MutableArraySequence<int>;
    using ML = MutableListSequence<int>;
    using IA = ImmutableArraySequence<int>;
    using IL = ImmutableListSequence<int>;

    Vector Values(int n) {
        Vector values(n);
        std::iota(values.begin(), values.end(), 0);
        return values;
    }

    Count Sum(const Sequence<int>& seq) {
        auto it = seq.GetEnumerator();
        Count sum = 0;
        while (it->MoveNext()) sum += it->GetCurrent();
        return sum;
    }

    enum class SeqOp { append, prepend, insert, indexed, enumerate, concat, slice,
                       build, append_sequence, append_all, pop_front, clear };

    int Lookups(int n) { return std::min(n, 64); }

    template <SeqOp op, class Seq>
    Sample SequenceOperation(int n) {
        auto values = Values(n);
        if constexpr (op == SeqOp::build || op == SeqOp::append_all || op == SeqOp::append_sequence) {
            std::unique_ptr<Seq> result;
            Seq source;
            if constexpr (op == SeqOp::append_sequence) source = Seq(values.data(), n);
            auto sample = Time([&] {
                typename Seq::Builder builder;
                if constexpr (op == SeqOp::build)
                    for (int value : values) builder.Append(value);
                if constexpr (op == SeqOp::append_all) builder.AppendAll(values.data(), n);
                if constexpr (op == SeqOp::append_sequence) builder.AppendSequence(source);
                result.reset(builder.Build());
            });
            Require(result->GetLength() == n && Sum(*result) == SumTo(n));
            sample.checksum = SumTo(n);
            return sample;
        } else {
            Seq seq(values.data(), n);
            std::unique_ptr<Sequence<int>> result;
            Sequence<int>* updated = &seq;
            Count sum = 0;
            auto sample = Time([&] {
                if constexpr (op == SeqOp::append) updated = seq.Append(n);
                if constexpr (op == SeqOp::prepend) updated = seq.Prepend(n);
                if constexpr (op == SeqOp::insert) updated = seq.InsertAt(n, n / 2);
                if constexpr (op == SeqOp::indexed)
                    for (int i = 0; i < Lookups(n); ++i) sum += seq.Get(Count(i) * n / Lookups(n));
                if constexpr (op == SeqOp::enumerate) sum = Sum(seq);
                if constexpr (op == SeqOp::concat) result.reset(seq.Concat(seq));
                if constexpr (op == SeqOp::slice) result.reset(seq.GetSubsequence(n / 4, n - 1));
                if constexpr (op == SeqOp::pop_front || op == SeqOp::clear) {
                    const int removals = op == SeqOp::clear ? n : 1;
                    for (int i = 0; i < removals; ++i) {
                        if constexpr (std::is_same_v<Seq, MA>)
                            seq.RemoveAt(op == SeqOp::clear ? seq.GetLength() - 1 : 0);
                        else seq.RemoveFirst();
                    }
                }
                Observe(updated);
                Observe(&sum);
            });
            if (updated != &seq) result.reset(updated);
            if constexpr (op == SeqOp::append || op == SeqOp::prepend || op == SeqOp::insert) {
                constexpr bool immutable = std::is_same_v<Seq, IA> || std::is_same_v<Seq, IL>;
                const int index = op == SeqOp::append ? n : op == SeqOp::prepend ? 0 : n / 2;
                Require((updated != &seq) == immutable && updated->Get(index) == n);
                if (immutable) Require(seq.GetLength() == n && Sum(seq) == SumTo(n));
                Require(updated->GetLength() == n + 1 && Sum(*updated) == SumTo(n + 1));
                sum = SumTo(n + 1);
            }
            if constexpr (op == SeqOp::indexed) {
                Count expected = 0;
                for (int i = 0; i < Lookups(n); ++i) expected += Count(i) * n / Lookups(n);
                Require(sum == expected);
            }
            if constexpr (op == SeqOp::enumerate) Require(sum == SumTo(n));
            if constexpr (op == SeqOp::concat || op == SeqOp::slice) {
                sum = op == SeqOp::concat ? 2 * SumTo(n) : SumTo(n) - SumTo(n / 4);
                Require(result->GetLength() == (op == SeqOp::concat ? 2 * n : n - n / 4));
                Require(Sum(*result) == sum);
            }
            if constexpr (op == SeqOp::pop_front || op == SeqOp::clear) {
                sum = op == SeqOp::clear ? 0 : SumTo(n);
                Require(seq.GetLength() == (op == SeqOp::clear ? 0 : n - 1) && Sum(seq) == sum);
            }
            sample.checksum = sum;
            return sample;
        }
    }

    enum class ShareOp { append, edit, copy_out };

    template <ShareOp op, template <class> class Container, class P>
    Sample ContainerOwners(int n) {
        Container<P> container;
        P shared = MakeOwner<P>(0);
        if constexpr (op != ShareOp::append)
            for (int i = 0; i < n; ++i) container.Append(shared);
        P recovered;
        auto sample = Time([&] {
            if constexpr (op == ShareOp::append)
                for (int i = 0; i < n; ++i) container.Append(shared);
            if constexpr (op == ShareOp::edit) *container.Get(n / 2) = n;
            if constexpr (op == ShareOp::copy_out) recovered = container.Get(n / 2);
            Observe(&container);
            Observe(&recovered);
        });
        Require(container.GetLength() == n);
        Require(Owners(shared) == Count(n) + (op == ShareOp::copy_out ? 2 : 1));
        if constexpr (op == ShareOp::copy_out) Require(Get(recovered) == Get(shared));
        Require(*shared == (op == ShareOp::edit ? n : 0));
        sample.checksum = Owners(shared) + *shared;
        return sample;
    }

    struct Variant {
        const char* name = nullptr;
        Sample (*run)(int) = nullptr;
    };
    using Variants = std::array<Variant, 4>;

    struct Scenario {
        std::string_view suite;
        const char* name;
        Variants variants;
        int (*operations)(int);
        int estimatedBytesPerItem;
        int maxSize = 100000;
    };

    int PerItem(int n) { return n; }
    int PerBatch(int) { return 1; }

    template <OwnerOp op>
    constexpr Variants UniqueVariants() {
        return {{{"UnqPtr", PointerOperation<op, Unique>},
                 {"std_unique", PointerOperation<op, StdUnique>}}};
    }

    template <OwnerOp op>
    constexpr Variants SharedVariants() {
        return {{{"ShrdPtr", PointerOperation<op, Shared>},
                 {"std_shared", PointerOperation<op, StdShared>}}};
    }

    template <ArrayOp op, bool withVector = false>
    constexpr Variants ArrayVariants() {
        Variants variants{{{"UnqPtr_array", ArrayOperation<op, Array>}}};
        if constexpr (op != ArrayOp::bounds) variants[1] = {"std_unique_array", ArrayOperation<op, StdArray>};
        if constexpr (withVector)
            variants[op == ArrayOp::bounds ? 1 : 2] = {"std_vector", ArrayOperation<op, Vector>};
        return variants;
    }

    template <SeqOp op, bool immutable = false>
    constexpr Variants SequenceVariants() {
        Variants variants{{{"mutable_array", SequenceOperation<op, MA>},
                           {"mutable_list", SequenceOperation<op, ML>}}};
        if constexpr (immutable) {
            variants[2] = {"immutable_array", SequenceOperation<op, IA>};
            variants[3] = {"immutable_list", SequenceOperation<op, IL>};
        }
        return variants;
    }

    template <ShareOp op>
    constexpr Variants ContainerVariants() {
        return {{{"array_ShrdPtr", ContainerOwners<op, MutableArraySequence, Shared>},
                 {"list_ShrdPtr", ContainerOwners<op, MutableListSequence, Shared>},
                 {"array_std_shared", ContainerOwners<op, MutableArraySequence, StdShared>},
                 {"list_std_shared", ContainerOwners<op, MutableListSequence, StdShared>}}};
    }

    const Scenario scenarios[] = {
        {"unq", "write", UniqueVariants<OwnerOp::write>(), PerItem, 128},
        {"unq", "move", UniqueVariants<OwnerOp::move>(), PerItem, 128},
        {"unq", "move_replace", UniqueVariants<OwnerOp::move_replace>(), PerItem, 160},
        {"unq", "swap", UniqueVariants<OwnerOp::swap>(), PerItem, 160},
        {"unq", "release", UniqueVariants<OwnerOp::release>(), PerItem, 128},
        {"unq", "reset", UniqueVariants<OwnerOp::reset>(), PerItem, 128},
        {"unq", "replace", UniqueVariants<OwnerOp::replace>(), PerItem, 128},
        {"unq", "upcast", {{{"UnqPtr", Upcast<UnqPtr>}, {"std_unique", Upcast<StdUniqueFor>}}},
         PerItem, 160},
        {"unq", "empty_access", {{{"UnqPtr", PointerOperation<OwnerOp::empty_access, Unique>},
                                   {"ShrdPtr", PointerOperation<OwnerOp::empty_access, Shared>}}},
         PerItem, 128, 10000},
        {"array", "allocate", ArrayVariants<ArrayOp::allocate, true>(), PerBatch, 32},
        {"array", "indexed_read", ArrayVariants<ArrayOp::read, true>(), PerItem, 32},
        {"array", "indexed_write", ArrayVariants<ArrayOp::write, true>(), PerItem, 32},
        {"array", "out_of_bounds", ArrayVariants<ArrayOp::bounds, true>(), PerBatch, 32},
        {"array", "move", ArrayVariants<ArrayOp::move>(), PerBatch, 32},
        {"array", "swap", ArrayVariants<ArrayOp::swap>(), PerBatch, 32},
        {"array", "release", ArrayVariants<ArrayOp::release>(), PerBatch, 32},
        {"array", "reset", ArrayVariants<ArrayOp::reset>(), PerBatch, 32},
        {"array", "replace", ArrayVariants<ArrayOp::replace, true>(), PerBatch, 32},
        {"array", "resize", {{{"DynamicArray", ResizeArray<DynamicArray<int>>},
                              {"std_vector", ResizeArray<Vector>}}}, PerBatch, 32},
        {"shared", "copy", SharedVariants<OwnerOp::copy>(), PerItem, 320},
        {"shared", "copy_replace", SharedVariants<OwnerOp::copy_replace>(), PerItem, 512},
        {"shared", "move", SharedVariants<OwnerOp::move>(), PerItem, 320},
        {"shared", "move_replace", SharedVariants<OwnerOp::move_replace>(), PerItem, 512},
        {"shared", "swap", SharedVariants<OwnerOp::swap>(), PerItem, 512},
        {"shared", "write", SharedVariants<OwnerOp::write>(), PerItem, 320},
        {"shared", "owner_count", SharedVariants<OwnerOp::count>(), PerItem, 320},
        {"shared", "reset_last", SharedVariants<OwnerOp::reset>(), PerItem, 320},
        {"shared", "reset_with_copy", SharedVariants<OwnerOp::reset_with_copy>(), PerItem, 320},
        {"shared", "replace", SharedVariants<OwnerOp::replace>(), PerItem, 320},
        {"shared", "promote", {{{"UnqPtr_to_ShrdPtr", Promote<Unique, Shared>},
                                {"std_unique_to_shared", Promote<StdUnique, StdShared>}}}, PerItem, 320},
        {"shared", "upcast_copy", {{{"ShrdPtr", Upcast<ShrdPtr, true>},
                                    {"std_shared", Upcast<std::shared_ptr, true>}}}, PerItem, 320},
        {"shared", "upcast_move", {{{"ShrdPtr", Upcast<ShrdPtr>},
                                    {"std_shared", Upcast<std::shared_ptr>}}}, PerItem, 320},
        {"containers", "append", SequenceVariants<SeqOp::append, true>(), PerBatch, 256},
        {"containers", "prepend", SequenceVariants<SeqOp::prepend, true>(), PerBatch, 256},
        {"containers", "insert_middle", SequenceVariants<SeqOp::insert, true>(), PerBatch, 256},
        {"containers", "indexed_read", SequenceVariants<SeqOp::indexed>(), Lookups, 128},
        {"containers", "enumerate", SequenceVariants<SeqOp::enumerate>(), PerItem, 128},
        {"containers", "concat", SequenceVariants<SeqOp::concat>(), PerBatch, 256},
        {"containers", "slice", SequenceVariants<SeqOp::slice>(), PerBatch, 256},
        {"containers", "remove_first", SequenceVariants<SeqOp::pop_front>(), PerBatch, 128},
        {"containers", "clear", SequenceVariants<SeqOp::clear>(), PerItem, 128},
        {"containers", "builder_append", SequenceVariants<SeqOp::build>(), PerItem, 128},
        {"containers", "builder_append_all", SequenceVariants<SeqOp::append_all>(), PerItem, 128},
        {"containers", "builder_append_sequence", SequenceVariants<SeqOp::append_sequence>(), PerItem, 256},
        {"containers", "append_shared", ContainerVariants<ShareOp::append>(), PerItem, 256},
        {"containers", "edit_shared", ContainerVariants<ShareOp::edit>(), PerBatch, 256},
        {"containers", "copy_shared_out", ContainerVariants<ShareOp::copy_out>(), PerBatch, 256},
    };

    int Batches(const Scenario& scenario, int n) {
        return std::clamp(4096 / n, scenario.suite == "array" ? 8 : 1, 64);
    }

    Sample Measure(const Variant& variant, int n, int batches) {
        Sample result{};
        for (int batch = 0; batch < batches; ++batch) {
            const auto before = Heap::GetStats();
            const auto sample = variant.run(n);
            const auto after = Heap::GetStats();
            Require(before.bytes == after.bytes && before.blocks == after.blocks);
            Require(batch == 0 || result.checksum == sample.checksum);
            result.ns += sample.ns;
            result.extraBytes = std::max(result.extraBytes, sample.extraBytes);
            result.allocations = std::max(result.allocations, sample.allocations);
            result.checksum = sample.checksum;
        }
        result.ns /= batches;
        return result;
    }

    void RunScenario(const Scenario& scenario, const BenchmarkOptions& options, std::ostream& csv,
                     int& measured, int& skipped) {
        const auto limit = std::min(options.maxObjects, scenario.maxSize);
        const auto variants = std::count_if(scenario.variants.begin(), scenario.variants.end(),
                                            [](const Variant& v) { return v.run != nullptr; });
        for (int n = 1;; n = n > limit / 10 ? limit : n * 10) {
            constexpr int maxRounds = 30;
            Sample rounds[4][maxRounds]{};
            const char* statuses[4]{};
            const auto estimate = Count(n) * scenario.estimatedBytesPerItem + 8192;
            const auto budget = Count(options.memoryLimitMiB) * 1024 * 1024;
            const int batches = Batches(scenario, n);
            std::optional<Count> checksum;
            for (int v = 0; v < variants; ++v)
                statuses[v] = estimate <= budget ? "ok" : "skipped_memory_limit";

            for (int round = 0; round < options.rounds; ++round) {
                for (int offset = 0; offset < variants; ++offset) {
                    const int v = (offset + round) % variants;
                    if (std::string_view(statuses[v]) != "ok") continue;
                    try {
                        auto& sample = rounds[v][round];
                        sample = Measure(scenario.variants[v], n, batches);
                        Require(!checksum || *checksum == sample.checksum);
                        checksum = sample.checksum;
                    } catch (const std::bad_alloc&) {
                        statuses[v] = "allocation_failed";
                    } catch (const std::runtime_error& error) {
                        throw std::runtime_error(std::string(scenario.suite) + "/" + scenario.name + "/" +
                                                 scenario.variants[v].name + ": " + error.what());
                    }
                }
            }

            const int operations = scenario.operations(n);
            for (int v = 0; v < variants; ++v) {
                csv << scenario.suite << ',' << scenario.name << ',' << scenario.variants[v].name << ','
                    << n << ',' << operations << ',' << options.rounds << ',' << batches << ',';
                if (std::string_view(statuses[v]) == "ok") {
                    auto* samples = rounds[v];
                    std::sort(samples, samples + options.rounds,
                              [](const Sample& a, const Sample& b) { return a.ns < b.ns; });
                    const auto& median = samples[options.rounds / 2];
                    csv << median.ns / operations << ',' << samples[0].ns / operations << ','
                        << samples[options.rounds - 1].ns / operations << ',' << median.extraBytes << ','
                        << median.allocations << ',' << median.checksum;
                    ++measured;
                } else {
                    csv << ",,,,,";
                    ++skipped;
                }
                csv << ',' << statuses[v] << '\n';
            }
            if (n == limit) break;
        }
    }
}

bool IsBenchmarkSuite(std::string_view suite) {
    return suite == "all" || suite == "lifecycle" ||
           std::any_of(std::begin(scenarios), std::end(scenarios),
                       [suite](const Scenario& s) { return s.suite == suite; });
}

void ListBenchmarks(std::ostream& output) {
    output << "lifecycle: allocate_read_destroy (raw, UnqPtr, ShrdPtr, std_unique, std_shared)\n";
    for (const Scenario& scenario : scenarios) {
        output << scenario.suite << ": " << scenario.name << " (";
        bool first = true;
        for (const Variant& variant : scenario.variants) {
            if (!variant.name) break;
            if (!first) output << ", ";
            output << variant.name;
            first = false;
        }
        output << ")\n";
    }
}

void RunOperationBenchmarks(const BenchmarkOptions& options, std::ostream& output) {
    const auto path = std::filesystem::path(options.outputDirectory) / "operations.csv";
    std::ofstream csv(path);
    csv.exceptions(std::ios::badbit | std::ios::failbit);
    csv << std::setprecision(12)
        << "suite,scenario,method,n,operations,rounds,batches,ns_per_op,min_ns_per_op,max_ns_per_op,"
           "extra_peak_bytes,allocations,checksum,status\n";
    int measured = 0;
    int skipped = 0;
    for (const Scenario& scenario : scenarios)
        if (options.suite == "all" || options.suite == scenario.suite)
            RunScenario(scenario, options, csv, measured, skipped);
    csv.close();
    output << "Операции: " << measured << " замеров, " << skipped << " пропусков. "
           << "Результаты: " << path.string() << '\n';
}
