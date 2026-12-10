#pragma once

#include <stdexcept>
#include "Sequence.h"
#include "LinkedList.h"
#include "IEnumerator.h"

template <class T>
class ListSequence : public Sequence<T> {
public:
    ListSequence();
    ListSequence(const T* items, int count);
    ListSequence(const LinkedList<T>& list);
    ListSequence(const ListSequence<T>& other);
    ListSequence<T>& operator=(const ListSequence<T>& other) = default;
    virtual ~ListSequence() = default;

    const T& GetFirst() const override;
    const T& GetLast() const override;
    const T& Get(int index) const override;
    int GetLength() const override;

    Sequence<T>* GetSubsequence(int startIndex, int endIndex) const override;
    Sequence<T>* Append(const T& item) override;
    Sequence<T>* Prepend(const T& item) override;
    Sequence<T>* InsertAt(const T& item, int index) override;
    Sequence<T>* Concat(const Sequence<T>& other) const override;

    T operator[](int index) const override; // это можно бы и убрать. O(n) операция. но оно особо не мешает поэтому оставлю
    Sequence<T>* operator+(const Sequence<T>& other) const override;

    UnqPtr<IEnumerator<T>> GetEnumerator() const override {
        return items_.GetEnumerator();
    }


protected:
    LinkedList<T> items_;

    // Пустой результат означает, что операция изменяет текущий контейнер.
    virtual UnqPtr<ListSequence<T>> CloneForWrite() const = 0;

    void AppendInternal(const T& item);
    void PrependInternal(const T& item);
    void InsertAtInternal(const T& item, int index);
};


template <class T>
class MutableListSequence : public ListSequence<T> {
public:
    MutableListSequence();
    MutableListSequence(const T* items, int count);
    MutableListSequence(const LinkedList<T>& list);
    MutableListSequence(const MutableListSequence<T>& other);
    MutableListSequence<T>& operator=(const MutableListSequence<T>& other) = default;

    void RemoveFirst();

    class Builder {
    private:
        UnqPtr<MutableListSequence<T>> seq_;
        void EnsureSequence();
    public:
        Builder() : seq_(UnqPtr<MutableListSequence<T>>::Make()) {}

        Builder(const Builder& other) = delete;
        Builder& operator=(const Builder& other) = delete;
        Builder(Builder&& other) noexcept = default;
        Builder& operator=(Builder&& other) noexcept = default;
        ~Builder() = default;

        Builder& Append(const T& item);
        Builder& AppendAll(const T* items, int count);
        Builder& AppendSequence(const Sequence<T>& other);
        MutableListSequence<T>* Build() { return BuildOwned().Release(); }
        UnqPtr<MutableListSequence<T>> BuildOwned();
    };

protected:
    UnqPtr<ListSequence<T>> CloneForWrite() const override;
};

template <class T>
class ImmutableListSequence : public ListSequence<T> {
public:
    ImmutableListSequence();
    ImmutableListSequence(const T* items, int count);
    ImmutableListSequence(const LinkedList<T>& list);
    ImmutableListSequence(const ImmutableListSequence<T>& other);
    ImmutableListSequence<T>& operator=(const ImmutableListSequence<T>& other) = default;

    UnqPtr<ImmutableListSequence<T>> AppendOwned(const T& item) const;

protected:
    UnqPtr<ListSequence<T>> CloneForWrite() const override;
};


#include "ListSequence.tpp"
