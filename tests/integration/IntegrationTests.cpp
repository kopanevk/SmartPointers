#include "support/Tests.h"
#include <smartpointers/UnqPtr.h>
#include <smartpointers/ShrdPtr.h>
#include <smartpointers/containers/ArraySequence.h>
#include <smartpointers/containers/ListSequence.h>

namespace {
    using namespace Test;

    // Проверяем владение, добавленное при интеграции указателей в lib.
    void ArrayStorageOwnership() {
        DynamicArray<int> source(2);
        source[0] = 42;
        int* address = &source[0];
        DynamicArray<int> moved(std::move(source));
        CHECK(source.GetSize() == 0 && &moved[0] == address && moved[0] == 42);

        DynamicArray<int> target(1);
        target = std::move(moved);
        CHECK(moved.GetSize() == 0 && &target[0] == address && target.GetSize() == 2);
        {
            Heap::Failure failure(0);
            THROWS(std::bad_alloc, target.Resize(4));
        }
        CHECK(target.GetSize() == 2 && &target[0] == address && target[0] == 42);
        target.Resize(0);
        CHECK(target.GetSize() == 0);

        // Первый элемент присваивается успешно, второй бросает исключение.
        struct Element {
            bool failOnAssign = false;
            Element& operator=(const Element& other) {
                if (other.failOnAssign) throw std::runtime_error("Assignment failed");
                failOnAssign = other.failOnAssign;
                return *this;
            }
        };
        DynamicArray<Element> elements(2);
        elements[1].failOnAssign = true;
        Element* original = &elements[0];
        const auto before = Heap::GetStats();
        THROWS(std::runtime_error, elements.Resize(4));
        CHECK(elements.GetSize() == 2 && &elements[0] == original && elements[1].failOnAssign);
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
    }

    void SharedOwnersInContainers() {
        struct Object {
            int& destroyed;
            ~Object() { ++destroyed; }
        };
        int destroyed = 0;
        ShrdPtr<Object> object(UnqPtr<Object>(new Object{destroyed}));
        DynamicArray<ShrdPtr<Object>> storage(2);
        storage[0] = object;
        storage[1] = object;
        CHECK(object.UseCount() == 3);
        storage.Resize(1);
        CHECK(object.UseCount() == 2 && destroyed == 0);
        storage.Resize(0);
        CHECK(object.UseCount() == 1 && destroyed == 0);

        MutableArraySequence<ShrdPtr<Object>> array;
        MutableListSequence<ShrdPtr<Object>> list;
        array.Append(object);
        list.Append(object);
        CHECK(object.UseCount() == 3);
        object.Reset();
        CHECK(destroyed == 0 && list.GetFirst().UseCount() == 2);
        array.RemoveAt(0);
        CHECK(destroyed == 0 && list.GetFirst().UseCount() == 1);
        list.RemoveFirst();
        CHECK(destroyed == 1);
    }

    void ListChainOwnership() {
        const auto before = Heap::GetStats();
        LinkedList<int> source;
        for (int i = 0; i < 50000; ++i) source.Append(7);
        const int* address = &source.GetFirst();
        LinkedList<int> moved(std::move(source));
        CHECK(source.GetLength() == 0 && &moved.GetFirst() == address);

        LinkedList<int> target;
        target.Append(99);
        target = std::move(moved);
        CHECK(moved.GetLength() == 0 && &target.GetFirst() == address);
        CHECK(target.GetLength() == 50000 && target.GetFirst() == 7);
        target = LinkedList<int>();
        CHECK(target.GetLength() == 0);
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
    }

    void PartialListCleanup() {
        struct Element {
            bool failOnCopy;
            Element(bool failOnCopy) : failOnCopy(failOnCopy) {}
            Element(const Element& other) : failOnCopy(other.failOnCopy) {
                if (failOnCopy) throw std::runtime_error("Copy failed");
            }
        };
        Element elements[3]{{false}, {true}, {false}};
        const auto before = Heap::GetStats();
        THROWS(std::runtime_error, LinkedList<Element>(elements, 3));
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);

        int items[3]{10, 20, 30};
        LinkedList<int> source(items, 3);
        LinkedList<int> target;
        target.Append(42);
        const auto assigned = Heap::GetStats();
        {
            // Первый узел копии создан; выделение второго завершается ошибкой.
            Heap::Failure failure(1);
            THROWS(std::bad_alloc, target = source);
        }
        CHECK(target.GetLength() == 1 && target.GetFirst() == 42);
        CHECK(source.GetLength() == 3 && source.GetFirst() == 10);
        CHECK(Heap::GetStats().blocks == assigned.blocks && Heap::GetStats().bytes == assigned.bytes);
    }

    void ImmutableTemporaryCleanup() {
        int item = 42;
        ImmutableArraySequence<int> array(&item, 1);
        ImmutableListSequence<int> list(&item, 1);
        const auto before = Heap::GetStats();

        // Копия контейнера и её хранилище созданы; добавление элемента не удаётся.
        {
            Heap::Failure failure(2);
            THROWS(std::bad_alloc, array.Append(item));
        }
        CHECK(array.GetLength() == 1 && array.GetFirst() == 42);
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
        {
            Heap::Failure failure(2);
            THROWS(std::bad_alloc, list.Append(item));
        }
        CHECK(list.GetLength() == 1 && list.GetFirst() == 42);
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
    }

    class BrokenEnumeration : public MutableArraySequence<int> {
        class Enumerator : public IEnumerator<int> {
        public:
            static inline int alive = 0;
            Enumerator() : visited_(false), value_(7) { ++alive; }
            ~Enumerator() override { --alive; }
            bool MoveNext() override {
                if (visited_) throw std::runtime_error("Enumeration failed");
                visited_ = true;
                return true;
            }
            const int& GetCurrent() const override { return value_; }
            void Reset() override { visited_ = false; }
        private:
            bool visited_;
            int value_;
        };
    public:
        IEnumerator<int>* GetEnumerator() const override { return new Enumerator; }
        static int LiveEnumerators() { return Enumerator::alive; }
    };

    void EnumeratorOwnership() {
        BrokenEnumeration source;
        MutableArraySequence<int> array;
        MutableListSequence<int> list;
        const auto before = Heap::GetStats();
        THROWS(std::runtime_error, array.Concat(source));
        THROWS(std::runtime_error, list.Concat(source));
        CHECK(BrokenEnumeration::LiveEnumerators() == 0);
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);

        MutableArraySequence<int>::Builder arrayBuilder;
        MutableListSequence<int>::Builder listBuilder;
        THROWS(std::runtime_error, arrayBuilder.AppendSequence(source));
        THROWS(std::runtime_error, listBuilder.AppendSequence(source));
        CHECK(BrokenEnumeration::LiveEnumerators() == 0);
        UnqPtr<MutableArraySequence<int>> arrayResult(arrayBuilder.Build());
        UnqPtr<MutableListSequence<int>> listResult(listBuilder.Build());
    }

    void PolymorphicContainerOwnership() {
        const auto before = Heap::GetStats();
        UnqPtr<MutableArraySequence<int>> unique(new MutableArraySequence<int>());
        unique->Append(42);
        ShrdPtr<MutableArraySequence<int>> concrete(std::move(unique));
        ShrdPtr<Sequence<int>> base = concrete;
        CHECK(!unique && concrete.UseCount() == 2 && base.UseCount() == 2);
        concrete.Reset();
        CHECK(base.UseCount() == 1 && base->GetFirst() == 42);
        base.Reset();
        CHECK(Heap::GetStats().blocks == before.blocks && Heap::GetStats().bytes == before.bytes);
    }

    template <class SequenceType>
    void CheckBuilderOwnership() {
        using Builder = typename SequenceType::Builder;
        static_assert(!std::is_copy_constructible<Builder>::value);
        static_assert(!std::is_copy_assignable<Builder>::value);
        auto object = ShrdPtr<int>(UnqPtr<int>(new int(7)));
        auto replaced = ShrdPtr<int>(UnqPtr<int>(new int(99)));
        Builder source;
        source.Append(object);
        Builder target;
        target.Append(replaced);
        CHECK(object.UseCount() == 2 && replaced.UseCount() == 2);
        target = std::move(source);
        CHECK(object.UseCount() == 2 && replaced.UseCount() == 1);
        replaced.Reset();

        source.Append(object);
        Builder moved(std::move(target));
        CHECK(object.UseCount() == 3);
        {
            Heap::Failure failure(0);
            THROWS(std::bad_alloc, moved.Build());
        }
        CHECK(object.UseCount() == 3 && *object == 7);
        UnqPtr<SequenceType> first(moved.Build());
        UnqPtr<SequenceType> second(source.Build());
        CHECK(first->GetFirst().Get() == object.Get() && second->GetFirst().Get() == object.Get());
        CHECK(object.UseCount() == 3);
        first.Reset();
        CHECK(object.UseCount() == 2);
        second.Reset();
        CHECK(object.UseCount() == 1);
        object.Reset();
        CHECK(!object);
    }

    void BuilderOwnership() {
        CheckBuilderOwnership<MutableArraySequence<ShrdPtr<int>>>();
        CheckBuilderOwnership<MutableListSequence<ShrdPtr<int>>>();
    }
}

void Test::RunIntegrationTests(Runner& runner) {
    runner.Run("Integration array buffer ownership and failed replacement", ArrayStorageOwnership);
    runner.Run("Integration containers retain and release shared owners", SharedOwnersInContainers);
    runner.Run("Integration moves and iterative destruction of an owned node chain", ListChainOwnership);
    runner.Run("Integration partial node chains are released on failure", PartialListCleanup);
    runner.Run("Integration temporary immutable results are released on failure", ImmutableTemporaryCleanup);
    runner.Run("Integration enumerators and partial results have owners", EnumeratorOwnership);
    runner.Run("Integration pointers own polymorphic containers", PolymorphicContainerOwnership);
    runner.Run("Integration builders transfer ownership and preserve it on failure", BuilderOwnership);
}
