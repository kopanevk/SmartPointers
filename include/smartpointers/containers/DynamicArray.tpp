#include <stdexcept>
#include "DynamicArray.h"


template <class T>
DynamicArray<T>::DynamicArray()
    : data_(), size_(0) {
}

template <class T>
DynamicArray<T>::DynamicArray(int size)
    : data_(UnqPtr<T[]>::MakeArray(size)), size_(size) {
}

template <class T>
DynamicArray<T>::DynamicArray(const T* items, int count)
    : DynamicArray(count) {
    if (items == nullptr && count > 0)
        throw std::invalid_argument("Items cannot be null");
    for (int i = 0; i < size_; ++i)
        data_[i] = items[i];
}

template <class T>
DynamicArray<T>::DynamicArray(const DynamicArray<T>& other)
    : DynamicArray(other.size_) {
    for (int i = 0; i < size_; ++i)
        data_[i] = other.data_[i];
}

template <class T>
DynamicArray<T>::DynamicArray(DynamicArray<T>&& other) noexcept
    : data_(std::move(other.data_)), size_(other.size_) {
    other.size_ = 0;
}

template <class T>
DynamicArray<T>& DynamicArray<T>::operator=(const DynamicArray<T>& other) {
    if (this != &other) {
        DynamicArray<T> incoming(other);
        Swap(incoming);
    }
    return *this;
}

template <class T>
DynamicArray<T>& DynamicArray<T>::operator=(DynamicArray<T>&& other) noexcept {
    if (this != &other) {
        DynamicArray<T> incoming(std::move(other));
        Swap(incoming);
    }
    return *this;
}

template <class T>
DynamicArray<T>::~DynamicArray() {
}

template <class T>
void DynamicArray<T>::CheckIndex(int index) const {
    if (index < 0 || index >= size_)
        throw std::out_of_range("Index is out of range");
}

template <class T>
const T& DynamicArray<T>::Get(int index) const {
    CheckIndex(index);
    return data_[index];
}

template <class T>
int DynamicArray<T>::GetSize() const {
    return size_;
}

template <class T>
void DynamicArray<T>::Set(int index, const T& value) {
    CheckIndex(index);
    data_[index] = value;
}

template <class T>
void DynamicArray<T>::Resize(int newSize) {
    if (newSize < 0)
        throw std::invalid_argument("New size cannot be negative");
    if (newSize == size_) return;
    UnqPtr<T[]> newData = UnqPtr<T[]>::MakeArray(newSize);
    int toCopy = (newSize < size_) ? newSize : size_;
    for (int i = 0; i < toCopy; ++i)
        newData[i] = data_[i];
    data_.Swap(newData);
    size_ = newSize;
}

template <class T>
void DynamicArray<T>::Swap(DynamicArray<T>& other) noexcept {
    data_.Swap(other.data_);
    std::swap(size_, other.size_);
}


template <class T>
T& DynamicArray<T>::operator[](int index) {
    CheckIndex(index);
    return data_[index];
}

template <class T>
const T& DynamicArray<T>::operator[](int index) const {
    CheckIndex(index);
    return data_[index];
}
