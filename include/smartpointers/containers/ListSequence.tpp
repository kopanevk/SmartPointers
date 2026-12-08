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
    ListSequence<T>* instance = GetInstance();
    UnqPtr<ListSequence<T>> copy(instance == this ? nullptr : instance);
    instance->AppendInternal(item);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ListSequence<T>::Prepend(const T& item) {
    ListSequence<T>* instance = GetInstance();
    UnqPtr<ListSequence<T>> copy(instance == this ? nullptr : instance);
    instance->PrependInternal(item);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ListSequence<T>::InsertAt(const T& item, int index) {
    if (index < 0 || index > GetLength())
        throw std::out_of_range("Index is out of range");
    ListSequence<T>* instance = GetInstance();
    UnqPtr<ListSequence<T>> copy(instance == this ? nullptr : instance);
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
    UnqPtr<MutableListSequence<T>> result(new MutableListSequence<T>());

    UnqPtr<IEnumerator<T>> en1(this->GetEnumerator());
    while (en1->MoveNext())
        result->AppendInternal(en1->GetCurrent());
    UnqPtr<IEnumerator<T>> en2(other.GetEnumerator());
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
ListSequence<T>* MutableListSequence<T>::GetInstance() {
    return this;
}

template <class T>
ListSequence<T>* MutableListSequence<T>::Clone() const {
    return new MutableListSequence<T>(*this);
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
ListSequence<T>* ImmutableListSequence<T>::GetInstance() {
    return Clone();
}

template <class T>
ListSequence<T>* ImmutableListSequence<T>::Clone() const {
    return new ImmutableListSequence<T>(*this);
}

// Builder

template <class T>
void MutableListSequence<T>::Builder::EnsureSequence() {
    if (!seq_) seq_.Reset(new MutableListSequence<T>());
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
    UnqPtr<IEnumerator<T>> en(other.GetEnumerator());
    while (en->MoveNext())
        seq_->Append(en->GetCurrent());
    return *this;
}

template <class T>
MutableListSequence<T>*
MutableListSequence<T>::Builder::Build() {
    UnqPtr<MutableListSequence<T>> replacement(new MutableListSequence<T>());
    if (seq_) seq_.Swap(replacement);
    return replacement.Release();
}
