#include "support/Tests.h"
#include <smartpointers/UnqPtr.h>
#include <smartpointers/ShrdPtr.h>

namespace {
    using namespace Test;

    static_assert(std::is_nothrow_copy_constructible<ShrdPtr<int>>::value);
    static_assert(!std::is_constructible<ShrdPtr<int>, int*>::value);
    static_assert(!std::is_assignable<ShrdPtr<int>&, ShrdPtr<const int>>::value);
    static_assert(!std::is_constructible<ShrdPtr<Right>, UnqPtr<PrivateDerived>&&>::value);
    static_assert(!std::is_constructible<ShrdPtr<Right>, UnqPtr<AmbiguousDerived>&&>::value);
    static_assert(std::is_constructible<ShrdPtr<Right>, ShrdPtr<Derived>>::value);
    static_assert(!std::is_constructible<ShrdPtr<Derived>, ShrdPtr<Right>>::value);
    static_assert(!std::is_constructible<ShrdPtr<int>, UnqPtr<int[]>&&>::value);
    static_assert(!std::is_constructible<ShrdPtr<int>, ShrdPtr<double>>::value);
    static_assert(!std::is_constructible<ShrdPtr<int>, ShrdPtr<const int>>::value);

    void SharedLifetime() {
        ShrdPtr<int> empty;
        CHECK(!empty && empty.UseCount() == 0);
        THROWS(std::logic_error, *empty);
        ShrdPtr<Right> emptyObject;
        THROWS(std::logic_error, emptyObject->right);
        ShrdPtr<int> emptyCopy(empty);
        CHECK(emptyCopy.UseCount() == 0);

        auto unique = UnqPtr<int>::Make(42);
        ShrdPtr<int> first(std::move(unique));
        CHECK(!unique && first.UseCount() == 1 && *first == 42);
        auto second = first;
        CHECK(first.UseCount() == 2 && second.Get() == first.Get());
        ShrdPtr<int> third(std::move(second));
        CHECK(!second && second.UseCount() == 0 && third.UseCount() == 2);

        auto& same = first;
        first = same;
        first = std::move(same);
        CHECK(first.UseCount() == 2);
        first = std::move(third);
        CHECK(!third && first.UseCount() == 1 && *first == 42);
        first.Reset();
        CHECK(!first && first.UseCount() == 0);

        // Деструктор должен вызываться ровно один раз, у последнего владельца.
        struct Object {
            int& destroyed;
            explicit Object(int& destroyed) : destroyed(destroyed) {}
            ~Object() { ++destroyed; }
        };
        int destroyed = 0;
        {
            ShrdPtr<Object> owner(UnqPtr<Object>::Make(destroyed));
            auto copy = owner;
            owner.Reset();
            CHECK(destroyed == 0 && copy.UseCount() == 1);
            copy.Reset();
            CHECK(destroyed == 1);
            copy.Reset();
            CHECK(destroyed == 1);
            owner = ShrdPtr<Object>(UnqPtr<Object>::Make(destroyed));
        }
        CHECK(destroyed == 2);
    }

    void SharedAssignments() {
        ShrdPtr<int> first(UnqPtr<int>::Make(1));
        ShrdPtr<int> second(UnqPtr<int>::Make(2));
        first = second;
        CHECK(first.UseCount() == 2 && first.Get() == second.Get() && *first == 2);
        first = ShrdPtr<int>(UnqPtr<int>::Make(3));
        CHECK(first.UseCount() == 1 && second.UseCount() == 1);
        first.Swap(second);
        CHECK(*first == 2 && *second == 3);
        first = ShrdPtr<int>(UnqPtr<int>::Make(4));
        CHECK(*first == 4 && first.UseCount() == 1);
        first.Reset();
        CHECK(!first && first.UseCount() == 0 && *second == 3);
    }

    void SharedPolymorphism() {
        auto derived = ShrdPtr<Derived>(UnqPtr<Derived>::Make());
        Right* expected = static_cast<Right*>(derived.Get());
        ShrdPtr<Right> right = derived;
        ShrdPtr<Left> left = derived;
        ShrdPtr<const Right> constant = right;
        CHECK(right.Get() == expected);
        CHECK(derived.UseCount() == 4 && right.UseCount() == 4 && constant.UseCount() == 4);
        ShrdPtr<const Right> moved(std::move(right));
        CHECK(!right && moved.UseCount() == 4);
        derived.Reset();
        left.Reset();
        constant.Reset();
        CHECK(moved.UseCount() == 1 && moved->right == 2 && Derived::alive == 1);
        moved.Reset();
        CHECK(Derived::alive == 0);

        ShrdPtr<Right> fromUnique(UnqPtr<Derived>::Make());
        CHECK(fromUnique.UseCount() == 1 && fromUnique->right == 2);
        ShrdPtr<VirtualBase> virtualBase(UnqPtr<VirtualDerived>::Make());
        CHECK(virtualBase->value == 3);
    }

    void SharedCopiesDoNotAllocate() {
        auto derived = ShrdPtr<Derived>(UnqPtr<Derived>::Make());
        Heap::Failure failure(0);
        ShrdPtr<Right> first = derived;
        ShrdPtr<Right> second;
        second = derived;
        ShrdPtr<const Right> third(std::move(first));
        CHECK(derived.UseCount() == 3 && !first && third->right == 2);
    }

    void SharedAllocationFailures() {
        for (int failAt = 0; failAt < 2; ++failAt) {
            auto unique = UnqPtr<int>::Make(42);
            int* address = unique.Get();
            const auto before = Heap::GetStats();
            {
                Heap::Failure failure(failAt);
                THROWS(std::bad_alloc, [&] {
                    ShrdPtr<int> candidate(std::move(unique));
                    Observe(&candidate);
                }());
            }
            CHECK(unique.Get() == address && *unique == 42);
            CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
        }

        for (int failAt = 0; failAt < 2; ++failAt) {
            const auto before = Heap::GetStats();
            auto unique = UnqPtr<int>::Make(7);
            {
                Heap::Failure failure(failAt);
                THROWS(std::bad_alloc, [&] {
                    ShrdPtr<int> candidate{UnqPtr<int>(std::move(unique))};
                    Observe(&candidate);
                }());
            }
            CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
        }

        ShrdPtr<int> current(UnqPtr<int>::Make(1));
        int* address = current.Get();
        const auto before = Heap::GetStats();
        auto incoming = UnqPtr<int>::Make(2);
        {
            Heap::Failure failure(1);
            THROWS(std::bad_alloc, current = ShrdPtr<int>(UnqPtr<int>(std::move(incoming))));
        }
        CHECK(current.Get() == address && *current == 1 && current.UseCount() == 1);
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
    }

    void SharedManyOwners() {
        const auto before = Heap::GetStats();
        ShrdPtr<int> object(UnqPtr<int>::Make(42));
        UnqPtr<ShrdPtr<int>[]> owners(new ShrdPtr<int>[10000], 10000);
        for (int i = 0; i < owners.GetSize(); ++i) owners[i] = object;
        CHECK(object.UseCount() == 10001);
        object.Reset();
        CHECK(owners[0].UseCount() == 10000 && *owners[0] == 42);
        owners.Reset();
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
    }

    void EmptyTransfersAndAssignments() {
        UnqPtr<Derived> unique;
        ShrdPtr<Derived> empty;
        {
            Heap::Failure failure(0);
            ShrdPtr<Right> fromUnique(std::move(unique));
            ShrdPtr<Right> copy(empty);
            ShrdPtr<const Right> moved(std::move(copy));
            CHECK(!fromUnique && !copy && !moved && moved.UseCount() == 0);
        }
        ShrdPtr<Derived> owner(UnqPtr<Derived>::Make());
        owner = empty;
        CHECK(!owner && Derived::alive == 0);
        owner = ShrdPtr<Derived>(UnqPtr<Derived>::Make());
        owner = std::move(empty);
        CHECK(!owner && !empty && Derived::alive == 0);
        owner.Reset();
    }

    void ConvertingAssignments() {
        ShrdPtr<Derived> source(UnqPtr<Derived>::Make());
        ShrdPtr<Right> target(UnqPtr<Derived>::Make());
        target = source;
        CHECK(Derived::alive == 1 && source.UseCount() == 2 && target.UseCount() == 2);
        ShrdPtr<const Right> constant;
        constant = source;
        CHECK(source.UseCount() == 3 && constant.Get() == target.Get());
        target = std::move(source);
        CHECK(!source && target.UseCount() == 2 && constant.UseCount() == 2);
        auto alias = target;
        target = alias;
        CHECK(target.UseCount() == 3 && alias.UseCount() == 3);
        ShrdPtr<Derived> empty;
        target = empty;
        CHECK(!target && constant.UseCount() == 2);
        constant = std::move(empty);
        CHECK(!constant && alias.UseCount() == 1);
        alias.Reset();
        CHECK(Derived::alive == 0);
    }

    void SharedReentrantReset() {
        struct Object {
            ShrdPtr<Object>* owner;
            explicit Object(ShrdPtr<Object>* owner) : owner(owner) {}
            ~Object() { owner->Reset(); }
        };
        ShrdPtr<Object> owner;
        owner = ShrdPtr<Object>(UnqPtr<Object>::Make(&owner));
        owner.Reset();
        CHECK(!owner && owner.UseCount() == 0);
    }

}

void Test::RunShrdPtrTests(Runner& runner) {
    runner.Run("ShrdPtr counts, copies and moves", SharedLifetime);
    runner.Run("ShrdPtr assignment between ownership groups", SharedAssignments);
    runner.Run("ShrdPtr shared ownership across base types", SharedPolymorphism);
    runner.Run("ShrdPtr copying and upcasting without allocations", SharedCopiesDoNotAllocate);
    runner.Run("ShrdPtr allocation failures preserve ownership", SharedAllocationFailures);
    runner.Run("ShrdPtr 10000 owners and array cleanup", SharedManyOwners);
    runner.Run("ShrdPtr empty transfers and assignments", EmptyTransfersAndAssignments);
    runner.Run("ShrdPtr converting assignments preserve the group", ConvertingAssignments);
    runner.Run("ShrdPtr reentrant reset", SharedReentrantReset);
}
