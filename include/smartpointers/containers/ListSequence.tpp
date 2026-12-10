#include "ListSequence.h"
#include <stdexcept>


template <class T>
ListSequence<T>::ListSequence()
    : items_() {
}

template <class T>
ListSequence<T>::ListSequence(const T* items, int count)
    : items_(items, count) {
}

template <class T>
ListSequence<T>::ListSequence(const LinkedList<T>& list)
    : items_(list) {
}

template <class T>
ListSequence<T>::ListSequence(const ListSequence<T>& other)
    : items_(other.items_) {
}

template <class T>
const T& ListSequence<T>::GetFirst() const {
    return items_.GetFirst();
}

template <class T>
const T& ListSequence<T>::GetLast() const {
    return items_.GetLast();
}

template <class T>
const T& ListSequence<T>::Get(int index) const {
    return items_.Get(index);
}


template <class T>
int ListSequence<T>::GetLength() const {
    return items_.GetLength();
}

template <class T>
void ListSequence<T>::AppendInternal(const T& item) {
    items_.Append(item);
}

template <class T>
void ListSequence<T>::PrependInternal(const T& item) {
    items_.Prepend(item);
}

template <class T>
void ListSequence<T>::InsertAtInternal(const T& item, int index) {
    items_.InsertAt(item, index);
}

template <class T>
Sequence<T>* ListSequence<T>::Append(const T& item) {
    auto copy = CloneForWrite();
    auto* instance = copy ? copy.Get() : this;
    instance->AppendInternal(item);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ListSequence<T>::Prepend(const T& item) {
    auto copy = CloneForWrite();
    auto* instance = copy ? copy.Get() : this;
    instance->PrependInternal(item);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ListSequence<T>::InsertAt(const T& item, int index) {
    if (index < 0 || index > GetLength())
        throw std::out_of_range("Index is out of range");
    auto copy = CloneForWrite();
    auto* instance = copy ? copy.Get() : this;
    instance->InsertAtInternal(item, index);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ListSequence<T>::GetSubsequence(int startIndex, int endIndex) const {
    if (startIndex < 0 || endIndex < 0 ||
        endIndex >= GetLength() || startIndex > endIndex)
        throw std::out_of_range("Invalid subsequence range");
    LinkedList<T> subList = items_.GetSubList(startIndex, endIndex);
    return new MutableListSequence<T>(subList);
}

template <class T>
Sequence<T>* ListSequence<T>::Concat(const Sequence<T>& other) const {
    auto result = UnqPtr<MutableListSequence<T>>::Make();

    auto en1 = this->GetEnumerator();
    while (en1->MoveNext())
        result->AppendInternal(en1->GetCurrent());
    auto en2 = other.GetEnumerator();
    while (en2->MoveNext())
        result->AppendInternal(en2->GetCurrent());
    return result.Release();
}

template <class T>
T ListSequence<T>::operator[](int index) const {
    return items_.Get(index);
}

template <class T>
Sequence<T>* ListSequence<T>::operator+(const Sequence<T>& other) const {
    return Concat(other);
}

// MutableListSequence

template <class T>
MutableListSequence<T>::MutableListSequence()
    : ListSequence<T>() {
}

template <class T>
MutableListSequence<T>::MutableListSequence(const T* items, int count)
    : ListSequence<T>(items, count) {
}

template <class T>
MutableListSequence<T>::MutableListSequence(const LinkedList<T>& list)
    : ListSequence<T>(list) {
}


template <class T>
MutableListSequence<T>::MutableListSequence(const MutableListSequence<T>& other)
    : ListSequence<T>(other) {
}

template <typename T>
void MutableListSequence<T>::RemoveFirst() {
    this->items_.PopFront();
}

template <class T>
UnqPtr<ListSequence<T>> MutableListSequence<T>::CloneForWrite() const {
    return {};
}

// ImmutableListSequence

template <class T>
ImmutableListSequence<T>::ImmutableListSequence()
    : ListSequence<T>() {
}

template <class T>
ImmutableListSequence<T>::ImmutableListSequence(const T* items, int count)
    : ListSequence<T>(items, count) {
}

template <class T>
ImmutableListSequence<T>::ImmutableListSequence(const LinkedList<T>& list)
    : ListSequence<T>(list) {
}

template <class T>
ImmutableListSequence<T>::ImmutableListSequence(const ImmutableListSequence<T>& other)
    : ListSequence<T>(other) {
}

template <class T>
UnqPtr<ListSequence<T>> ImmutableListSequence<T>::CloneForWrite() const {
    return UnqPtr<ImmutableListSequence<T>>::Make(*this);
}

template <class T>
UnqPtr<ImmutableListSequence<T>> ImmutableListSequence<T>::AppendOwned(const T& item) const {
    auto copy = UnqPtr<ImmutableListSequence<T>>::Make(*this);
    copy->AppendInternal(item);
    return copy;
}

// Builder

template <class T>
void MutableListSequence<T>::Builder::EnsureSequence() {
    if (!seq_) seq_ = UnqPtr<MutableListSequence<T>>::Make();
}

template <class T>
typename MutableListSequence<T>::Builder&
MutableListSequence<T>::Builder::Append(const T& item) {
    EnsureSequence();
    seq_->Append(item);
    return *this;
}

template <class T>
typename MutableListSequence<T>::Builder&
MutableListSequence<T>::Builder::AppendAll(const T* items, int count) {
    if (count < 0)
        throw std::invalid_argument("Count cannot be negative");
    if (items == nullptr && count > 0)
        throw std::invalid_argument("Items cannot be null");
    EnsureSequence();
    for (int i = 0; i < count; i++)
        seq_->Append(items[i]);
    return *this;
}

template <class T>
typename MutableListSequence<T>::Builder&
MutableListSequence<T>::Builder::AppendSequence(const Sequence<T>& other) {
    EnsureSequence();
    auto en = other.GetEnumerator();
    while (en->MoveNext())
        seq_->Append(en->GetCurrent());
    return *this;
}

template <class T>
UnqPtr<MutableListSequence<T>>
MutableListSequence<T>::Builder::BuildOwned() {
    auto replacement = UnqPtr<MutableListSequence<T>>::Make();
    if (seq_) seq_.Swap(replacement);
    return replacement;
}
