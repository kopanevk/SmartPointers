#include "ArraySequence.h"
#include <stdexcept>
#include <limits>


template <class T>
void ArraySequence<T>::EnsureCapacity(int required) {
    if (required < 0)
        throw std::length_error("Sequence is too large");
    if (required <= capacity_) return;
    int newCapacity = (capacity_ == 0) ? 1 : capacity_;
    while (newCapacity < required) {
        if (newCapacity > std::numeric_limits<int>::max() / 2) {
            newCapacity = required;
            break;
        }
        newCapacity *= 2;
    }
    items_.Resize(newCapacity);
    capacity_ = newCapacity;
}


template <class T>
ArraySequence<T>::ArraySequence()
    : items_(0), size_(0), capacity_(0) {
}

template <class T>
ArraySequence<T>::ArraySequence(const T* items, int count)
    : items_(0), size_(0), capacity_(0) {
    if (count < 0)
        throw std::invalid_argument("Count cannot be negative");
    if (items == nullptr && count > 0)
        throw std::invalid_argument("Items cannot be null");
    EnsureCapacity(count);
    for (int i = 0; i < count; ++i)
        items_.Set(i, items[i]);
    size_ = count;
}

template <class T>
ArraySequence<T>::ArraySequence(const ArraySequence<T>& other)
    : items_(0), size_(0), capacity_(0) {
    EnsureCapacity(other.size_);
    for (int i = 0; i < other.size_; ++i)
        items_.Set(i, other.items_.Get(i));
    size_ = other.size_;
}

template <class T>
ArraySequence<T>& ArraySequence<T>::operator=(const ArraySequence<T>& other) {
    if (this != &other) {
        DynamicArray<T> incoming(other.items_);
        items_ = std::move(incoming);
        size_ = other.size_;
        capacity_ = other.capacity_;
    }
    return *this;
}

template <class T>
const T& ArraySequence<T>::GetFirst() const {
    if (size_ == 0) throw std::out_of_range("Sequence is empty");
    return items_.Get(0);
}

template <class T>
const T& ArraySequence<T>::GetLast() const {
    if (size_ == 0) throw std::out_of_range("Sequence is empty");
    return items_.Get(size_ - 1);
}

template <class T>
const T& ArraySequence<T>::Get(int index) const {
    if (index < 0 || index >= size_)
        throw std::out_of_range("Index is out of range");
    return items_.Get(index);
}

template <class T>
int ArraySequence<T>::GetLength() const {
    return size_;
}

template <class T>
void ArraySequence<T>::AppendInternal(const T& item) {
    if (size_ == std::numeric_limits<int>::max())
        throw std::length_error("Sequence is too large");
    T value(item);
    EnsureCapacity(size_ + 1);
    items_.Set(size_, value);
    ++size_;
}

template <class T>
void ArraySequence<T>::PrependInternal(const T& item) {
    if (size_ == std::numeric_limits<int>::max())
        throw std::length_error("Sequence is too large");
    T value(item);
    EnsureCapacity(size_ + 1);
    for (int i = size_; i > 0; --i)
        items_.Set(i, items_.Get(i - 1));
    items_.Set(0, value);
    ++size_;
}

template <class T>
void ArraySequence<T>::InsertAtInternal(const T& item, int index) {
    if (index < 0 || index > size_)
        throw std::out_of_range("Index is out of range");
    if (size_ == std::numeric_limits<int>::max())
        throw std::length_error("Sequence is too large");
    T value(item);
    EnsureCapacity(size_ + 1);
    for (int i = size_; i > index; --i)
        items_.Set(i, items_.Get(i - 1));
    items_.Set(index, value);
    ++size_;
}

template <typename T>
void ArraySequence<T>::SetInternal(int index, const T& value) {
    if (index < 0 || index >= size_)
        throw std::out_of_range("Index is out of range");
    items_.Set(index, value);
}

template <typename T>
void ArraySequence<T>::RemoveAtInternal(int index) {
    if (index < 0 || index >= size_)
        throw std::out_of_range("Index is out of range");
    for (int i = index; i < size_ - 1; ++i)
        items_.Set(i, items_.Get(i + 1));
    items_.Set(size_ - 1, T());
    --size_;
}


template <class T>
Sequence<T>* ArraySequence<T>::Append(const T& item) {
    ArraySequence<T>* instance = GetInstance();
    UnqPtr<ArraySequence<T>> copy(instance == this ? nullptr : instance);
    instance->AppendInternal(item);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ArraySequence<T>::Prepend(const T& item) {
    ArraySequence<T>* instance = GetInstance();
    UnqPtr<ArraySequence<T>> copy(instance == this ? nullptr : instance);
    instance->PrependInternal(item);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ArraySequence<T>::InsertAt(const T& item, int index) {
    if (index < 0 || index > size_)
        throw std::out_of_range("Index is out of range");
    ArraySequence<T>* instance = GetInstance();
    UnqPtr<ArraySequence<T>> copy(instance == this ? nullptr : instance);
    instance->InsertAtInternal(item, index);
    return copy ? copy.Release() : instance;
}

template <class T>
Sequence<T>* ArraySequence<T>::GetSubsequence(int startIndex, int endIndex) const {
    if (startIndex < 0 || endIndex >= size_ || startIndex > endIndex)
        throw std::out_of_range("Invalid range");
    UnqPtr<MutableArraySequence<T>> result(new MutableArraySequence<T>());
    for (int i = startIndex; i <= endIndex; ++i)
        result->AppendInternal(items_.Get(i));
    return result.Release();
}

template <class T>
Sequence<T>* ArraySequence<T>::Concat(const Sequence<T>& other) const {
    UnqPtr<MutableArraySequence<T>> result(new MutableArraySequence<T>());
    for (int i = 0; i < size_; ++i)
        result->AppendInternal(items_.Get(i));

    UnqPtr<IEnumerator<T>> en(other.GetEnumerator());
    while (en->MoveNext())
        result->AppendInternal(en->GetCurrent());
    return result.Release();
}

template <class T>
T ArraySequence<T>::operator[](int index) const {
    return Get(index);
}

template <class T>
Sequence<T>* ArraySequence<T>::operator+(const Sequence<T>& other) const {
    return Concat(other);
}

// MutableArraySequence

template <class T>
MutableArraySequence<T>::MutableArraySequence()
    : ArraySequence<T>() {}

template <class T>
MutableArraySequence<T>::MutableArraySequence(const T* items, int count)
    : ArraySequence<T>(items, count) {}

template <class T>
MutableArraySequence<T>::MutableArraySequence(const MutableArraySequence<T>& other)
    : ArraySequence<T>(other) {}


template <typename T>
void MutableArraySequence<T>::Set(int index, const T& value) {
    this->SetInternal(index, value);
}

template <typename T>
void MutableArraySequence<T>::RemoveAt(int index) {
    this->RemoveAtInternal(index);
}

template <class T>
ArraySequence<T>* MutableArraySequence<T>::GetInstance() { return this; }

template <class T>
ArraySequence<T>* MutableArraySequence<T>::Clone() const {
    return new MutableArraySequence<T>(*this);
}

// ImmutableArraySequence

template <class T>
ImmutableArraySequence<T>::ImmutableArraySequence()
    : ArraySequence<T>() {}

template <class T>
ImmutableArraySequence<T>::ImmutableArraySequence(const T* items, int count)
    : ArraySequence<T>(items, count) {}

template <class T>
ImmutableArraySequence<T>::ImmutableArraySequence(const ImmutableArraySequence<T>& other)
    : ArraySequence<T>(other) {}

template <class T>
ArraySequence<T>* ImmutableArraySequence<T>::GetInstance() { return Clone(); }

template <class T>
ArraySequence<T>* ImmutableArraySequence<T>::Clone() const {
    return new ImmutableArraySequence<T>(*this);
}

// Builder

template <class T>
void MutableArraySequence<T>::Builder::EnsureSequence() {
    if (!seq_) seq_.Reset(new MutableArraySequence<T>());
}

template <class T>
typename MutableArraySequence<T>::Builder& MutableArraySequence<T>::Builder::Append(const T& item) {
    EnsureSequence();
    seq_->AppendInternal(item);
    return *this;
}

template <class T>
typename MutableArraySequence<T>::Builder& MutableArraySequence<T>::Builder::AppendAll(const T* items, int count) {
    if (count < 0)
        throw std::invalid_argument("Count cannot be negative");
    if (items == nullptr && count > 0)
        throw std::invalid_argument("Items cannot be null");
    EnsureSequence();
    for (int i = 0; i < count; ++i)
        seq_->AppendInternal(items[i]);
    return *this;
}

template <class T>
typename MutableArraySequence<T>::Builder& MutableArraySequence<T>::Builder::AppendSequence(const Sequence<T>& other) {
    EnsureSequence();
    UnqPtr<IEnumerator<T>> en(other.GetEnumerator());
    while (en->MoveNext())
        seq_->AppendInternal(en->GetCurrent());
    return *this;
}

template <class T>
MutableArraySequence<T>* MutableArraySequence<T>::Builder::Build() {
    UnqPtr<MutableArraySequence<T>> replacement(new MutableArraySequence<T>());
    if (seq_) seq_.Swap(replacement);
    return replacement.Release();
}
