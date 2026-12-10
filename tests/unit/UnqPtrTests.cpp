#include "support/Tests.h"
#include <smartpointers/UnqPtr.h>
#include <cstdint>

namespace {
    using namespace Test;

    static_assert(!std::is_copy_constructible<UnqPtr<int>>::value);
    static_assert(!std::is_copy_assignable<UnqPtr<int>>::value);
    static_assert(std::is_nothrow_move_constructible<UnqPtr<int>>::value);
    static_assert(std::is_nothrow_move_assignable<UnqPtr<int>>::value);
    static_assert(!std::is_constructible<UnqPtr<int>, int*>::value);
    static_assert(!std::is_constructible<UnqPtr<Right>, Derived*>::value);
    static_assert(std::is_assignable<UnqPtr<Right>&, UnqPtr<Derived>&&>::value);
    static_assert(!std::is_constructible<UnqPtr<Derived>, UnqPtr<Right>&&>::value);
    static_assert(!std::is_constructible<UnqPtr<Right>, PrivateDerived*>::value);
    static_assert(!std::is_constructible<UnqPtr<Right>, AmbiguousDerived*>::value);
    static_assert(!std::is_assignable<UnqPtr<int>&, UnqPtr<double>&&>::value);
    static_assert(!std::is_constructible<UnqPtr<int>, UnqPtr<const int>&&>::value);

    static_assert(!std::is_copy_constructible<UnqPtr<int[]>>::value);
    static_assert(!std::is_copy_assignable<UnqPtr<int[]>>::value);
    static_assert(!std::is_constructible<UnqPtr<Right[]>, Derived*, int>::value);
    static_assert(!std::is_constructible<UnqPtr<Right[]>, UnqPtr<Derived[]>&&>::value);
    static_assert(!std::is_constructible<UnqPtr<int>, UnqPtr<int[]>&&>::value);
    static_assert(!std::is_assignable<UnqPtr<int[]>&, UnqPtr<const int[]>&&>::value);
    static_assert(std::is_constructible<UnqPtr<const int[]>, UnqPtr<int[]>&&>::value);
    static_assert(std::is_assignable<UnqPtr<const int[]>&, UnqPtr<int[]>&&>::value);

    void EmptyAccess() {
        UnqPtr<int> empty;
        CHECK(!empty && empty.Get() == nullptr);
        THROWS(std::logic_error, *empty);
        UnqPtr<Right> emptyObject;
        THROWS(std::logic_error, emptyObject->right);
        empty.Reset();
        CHECK(empty.Release() == nullptr);
    }

    void MoveAndRelease() {
        int value = 42;
        auto first = UnqPtr<int>::Make(value);
        auto independent = UnqPtr<int>::Make(value);
        CHECK(first.Get() != &value && first.Get() != independent.Get());
        int* address = first.Get();
        UnqPtr<int> second(std::move(first));
        CHECK(!first && second.Get() == address && *second == 42);
        first = UnqPtr<int>::Make(7);
        first = std::move(second);
        CHECK(!second && first.Get() == address && *first == 42);
        auto& same = first;
        first = std::move(same);
        CHECK(first.Get() == address && *first == 42);
        int* released = first.Release();
        CHECK(!first && released == address && *released == 42);
        delete released;
        UnqPtr<int> empty(std::move(first));
        CHECK(!empty);
        empty = UnqPtr<int>::Make(9);
        empty = std::move(first);
        CHECK(!empty);
    }

    void ResetAndSwap() {
        auto owner = UnqPtr<int>::Make(1);
        owner = UnqPtr<int>::Make(2);
        CHECK(*owner == 2);
        UnqPtr<int> empty;
        owner.Swap(empty);
        CHECK(!owner && *empty == 2);
        empty.Swap(empty);
        CHECK(*empty == 2);
        empty.Reset();
        CHECK(!empty);
    }

    void Polymorphism() {
        auto derived = UnqPtr<Derived>::Make();
        Right* expected = static_cast<Right*>(derived.Get());
        UnqPtr<Right> right(std::move(derived));
        CHECK(!derived && right.Get() == expected && right->right == 2);
        right.Reset();
        CHECK(Derived::alive == 0);
        right = UnqPtr<Derived>::Make();
        CHECK(Derived::alive == 1 && right->right == 2);
        right = std::move(derived);
        CHECK(!right && Derived::alive == 0);
        UnqPtr<Right> direct = UnqPtr<Derived>::Make();
        CHECK(direct->right == 2);
        UnqPtr<VirtualBase> base = UnqPtr<VirtualDerived>::Make();
        CHECK(base->value == 3 && VirtualDerived::alive == 1);
        base.Reset();
        CHECK(VirtualDerived::alive == 0);
    }

    void ConstAndAlignment() {
        auto original = UnqPtr<int>::Make(42);
        UnqPtr<const int> constant(std::move(original));
        CHECK(!original && *constant == 42);
        auto constructed = UnqPtr<const int>::Make(9);
        CHECK(*constructed == 9);
        auto aligned = UnqPtr<Aligned>::Make();
        CHECK(reinterpret_cast<std::uintptr_t>(aligned.Get()) % alignof(Aligned) == 0);
        CHECK(aligned->value == 0);
        auto nonCopyable = UnqPtr<NonCopyable>::Make();
        CHECK(nonCopyable);
    }

    void FailedReplacementPreservesOwner() {
        // int не позволяет проверить вызов деструктора и исключение из конструктора.
        struct Object {
            int value;
            int& destroyed;
            Object(int value, int& destroyed, bool fail = false)
                : value(value), destroyed(destroyed) {
                if (fail) throw std::runtime_error("Construction failed");
            }
            ~Object() { ++destroyed; }
        };
        int destroyed = 0;
        {
            auto owner = UnqPtr<Object>::Make(42, destroyed);
            Object* address = owner.Get();
            THROWS(std::runtime_error, owner = UnqPtr<Object>::Make(9, destroyed, true));
            CHECK(owner.Get() == address && destroyed == 0);
            {
                Heap::Failure failure(0);
                THROWS(std::bad_alloc, owner = UnqPtr<Object>::Make(9, destroyed));
            }
            CHECK(owner.Get() == address && owner->value == 42 && destroyed == 0);
            owner = UnqPtr<Object>::Make(7, destroyed);
            CHECK(owner->value == 7 && destroyed == 1);
            Object* released = owner.Release();
            CHECK(!owner && destroyed == 1);
            delete released;
            CHECK(destroyed == 2);
            owner = UnqPtr<Object>::Make(8, destroyed);
        }
        CHECK(destroyed == 3);
    }

    void ReentrantReset() {
        struct Object {
            UnqPtr<Object>* owner;
            explicit Object(UnqPtr<Object>* owner) : owner(owner) {}
            ~Object() { owner->Reset(); }
        };
        UnqPtr<Object> owner;
        owner = UnqPtr<Object>::Make(&owner);
        owner.Reset();
        CHECK(!owner);
    }

    void ArraySizesAndBounds() {
        auto empty = UnqPtr<int[]>::MakeArray(0);
        CHECK(!empty && empty.GetSize() == 0 && empty.Release() == nullptr);
        THROWS(std::out_of_range, empty[0]);
        THROWS(std::invalid_argument, UnqPtr<int[]>::MakeArray(-1));
        THROWS(std::invalid_argument, UnqPtr<int[]>(static_cast<int*>(nullptr), 1));
        UnqPtr<int[]> null(static_cast<int*>(nullptr), 0);
        CHECK(!null && null.GetSize() == 0);

        auto zeros = UnqPtr<int[]>::MakeArray(3);
        CHECK(zeros[0] == 0 && zeros[1] == 0 && zeros[2] == 0);
        UnqPtr<int[]> values(new int[3]{10, 20, 30}, 3);
        CHECK(values.GetSize() == 3 && values[0] == 10 && values[1] == 20 && values[2] == 30);
        values[2] = 42;
        CHECK(values[2] == 42);
        THROWS(std::out_of_range, values[-1]);
        THROWS(std::out_of_range, values[3]);
    }

    void ArrayMoveAndSwap() {
        UnqPtr<int[]> source(new int[3]{10, 20, 42}, 3);
        int* address = source.Get();
        UnqPtr<int[]> moved(std::move(source));
        CHECK(!source && source.GetSize() == 0 && moved.Get() == address);
        UnqPtr<int[]> target(new int[1]{7}, 1);
        target = std::move(moved);
        CHECK(!moved && moved.GetSize() == 0 && target.GetSize() == 3);
        auto& same = target;
        target = std::move(same);
        CHECK(target.Get() == address && target[2] == 42);
        target.Swap(source);
        CHECK(!target && target.GetSize() == 0 && source.Get() == address);
        CHECK(source.GetSize() == 3 && source[0] == 10 && source[1] == 20);
        source = std::move(target);
        CHECK(!source && source.GetSize() == 0);
    }

    void ArrayConstConversionAndRelease() {
        UnqPtr<int[]> values(new int[2]{7, 42}, 2);
        UnqPtr<const int[]> constant(std::move(values));
        CHECK(!values && values.GetSize() == 0 && constant[1] == 42);
        UnqPtr<int[]> replacement(new int[1]{9}, 1);
        constant = std::move(replacement);
        CHECK(!replacement && constant.GetSize() == 1 && constant[0] == 9);
        const int* released = constant.Release();
        CHECK(!constant && constant.GetSize() == 0 && released[0] == 9);
        delete[] released;
    }

    void ArrayResetAndInvalidInput() {
        const auto before = Heap::GetStats();
        THROWS(std::invalid_argument, UnqPtr<int[]>(new int[2]{}, -1));
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
        UnqPtr<int[]> owner(new int[2]{10, 20}, 2);
        int* address = owner.Get();
        owner.Reset(address, 2);
        CHECK(owner.Get() == address && owner[0] == 10 && owner[1] == 20);
        const auto owned = Heap::GetStats();
        THROWS(std::invalid_argument, owner.Reset(address, 3));
        THROWS(std::invalid_argument, owner.Reset(new int[3]{}, -1));
        THROWS(std::invalid_argument, owner.Reset(static_cast<int*>(nullptr), 1));
        CHECK(owner.Get() == address && owner.GetSize() == 2 && owner[1] == 20);
        CHECK(Heap::GetStats().blocks == owned.blocks && Heap::GetStats().bytes == owned.bytes);
        owner.Reset(new int[1]{42}, 1);
        CHECK(owner.GetSize() == 1 && owner[0] == 42);
        owner.Reset(static_cast<int*>(nullptr), 0);
        CHECK(!owner && owner.GetSize() == 0);
        owner.Reset();
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
    }

    void ArrayConstructionAndAllocationFailures() {
        // Третий элемент бросает исключение; первые два должны быть уничтожены.
        struct Element {
            int& alive;
            Element(int& alive, bool fail = false) : alive(alive) {
                if (fail) throw std::runtime_error("Element construction failed");
                ++alive;
            }
            ~Element() { --alive; }
        };
        int alive = 0;
        {
            UnqPtr<Element[]> owner(new Element[2]{{alive}, {alive}}, 2);
            Element* address = owner.Get();
            THROWS(std::runtime_error,
                   owner.Reset(new Element[3]{{alive}, {alive}, {alive, true}}, 3));
            CHECK(owner.Get() == address && owner.GetSize() == 2 && alive == 2);
            {
                Heap::Failure failure(0);
                THROWS(std::bad_alloc, UnqPtr<int[]>::MakeArray(4));
            }
            CHECK(owner.Get() == address && owner.GetSize() == 2 && alive == 2);
            Element* released = owner.Release();
            CHECK(!owner && owner.GetSize() == 0 && alive == 2);
            delete[] released;
            CHECK(alive == 0);
            owner.Reset(new Element[2]{{alive}, {alive}}, 2);
        }
        CHECK(alive == 0);
    }
}

void Test::RunUnqPtrTests(Runner& runner) {
    runner.Run("UnqPtr empty access throws", EmptyAccess);
    runner.Run("UnqPtr move, self-move and release", MoveAndRelease);
    runner.Run("UnqPtr reset and swap preserve one owner", ResetAndSwap);
    runner.Run("UnqPtr nonvirtual and virtual base conversions", Polymorphism);
    runner.Run("UnqPtr const, alignment and noncopyable objects", ConstAndAlignment);
    runner.Run("UnqPtr failed replacement preserves owner", FailedReplacementPreservesOwner);
    runner.Run("UnqPtr reentrant reset", ReentrantReset);
}

void Test::RunUnqPtrArrayTests(Runner& runner) {
    runner.Run("UnqPtr array sizes, initialization and bounds", ArraySizesAndBounds);
    runner.Run("UnqPtr array move, self-move and swap", ArrayMoveAndSwap);
    runner.Run("UnqPtr array const conversion and release", ArrayConstConversionAndRelease);
    runner.Run("UnqPtr array reset rejects invalid input without leaks", ArrayResetAndInvalidInput);
    runner.Run("UnqPtr array partial construction and allocation failures", ArrayConstructionAndAllocationFailures);
}
