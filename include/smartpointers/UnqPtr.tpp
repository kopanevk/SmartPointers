#include "UnqPtr.h"

template <class T>
UnqPtr<T>::UnqPtr() noexcept
    : ptr_(nullptr), owned_(nullptr), deleter_(nullptr) {
}

template <class T>
template <class U, class>
UnqPtr<T>::UnqPtr(U* ptr) noexcept
    : ptr_(ptr), owned_(ptr),
      deleter_(ptr == nullptr ? nullptr : &DeleteObject<std::remove_cv_t<U>>) {
}

template <class T>
template <class... Args>
UnqPtr<T> UnqPtr<T>::Make(Args&&... args) {
    return UnqPtr<T>(new std::remove_volatile_t<T>(std::forward<Args>(args)...));
}

template <class T>
UnqPtr<T> MakeUnq(const T& value) {
    return UnqPtr<T>::Make(value);
}

template <class T, class... Args>
UnqPtr<T> MakeUnq(Args&&... args) {
    return UnqPtr<T>::Make(std::forward<Args>(args)...);
}

template <class T>
UnqPtr<T>::UnqPtr(UnqPtr<T>&& other) noexcept
    : ptr_(other.ptr_), owned_(other.owned_), deleter_(other.deleter_) {
    other.Clear();
}

template <class T>
template <class U, class>
UnqPtr<T>::UnqPtr(UnqPtr<U>&& other) noexcept
    : ptr_(other.ptr_), owned_(other.owned_), deleter_(other.deleter_) {
    other.Clear();
}

template <class T>
UnqPtr<T>& UnqPtr<T>::operator=(UnqPtr<T>&& other) noexcept {
    if (this != &other) {
        UnqPtr<T> incoming(std::move(other));
        Swap(incoming);
    }
    return *this;
}

template <class T>
template <class U, class>
UnqPtr<T>& UnqPtr<T>::operator=(UnqPtr<U>&& other) noexcept {
    UnqPtr<T> incoming(std::move(other));
    Swap(incoming);
    return *this;
}

template <class T>
UnqPtr<T>::~UnqPtr() {
    Reset();
}

template <class T>
template <class U>
void UnqPtr<T>::DeleteObject(const void* ptr) noexcept {
    static_assert(sizeof(U) > 0, "Object type must be complete at ownership acquisition");
    delete static_cast<const U*>(ptr);
}

template <class T>
void UnqPtr<T>::Clear() noexcept {
    ptr_ = nullptr;
    owned_ = nullptr;
    deleter_ = nullptr;
}

template <class T>
T* UnqPtr<T>::Get() const noexcept {
    return ptr_;
}

template <class T>
T* UnqPtr<T>::Release() noexcept {
    T* result = ptr_;
    Clear();
    return result;
}

template <class T>
void UnqPtr<T>::Reset() noexcept {
    const void* oldOwned = owned_;
    auto oldDeleter = deleter_;
    Clear();
    if (oldDeleter != nullptr) oldDeleter(oldOwned);
}

template <class T>
void UnqPtr<T>::Swap(UnqPtr<T>& other) noexcept {
    std::swap(ptr_, other.ptr_);
    std::swap(owned_, other.owned_);
    std::swap(deleter_, other.deleter_);
}

template <class T>
T& UnqPtr<T>::operator*() const {
    if (ptr_ == nullptr)
        throw std::logic_error("UnqPtr is empty");
    return *ptr_;
}

template <class T>
T* UnqPtr<T>::operator->() const {
    if (ptr_ == nullptr)
        throw std::logic_error("UnqPtr is empty");
    return ptr_;
}

template <class T>
UnqPtr<T>::operator bool() const noexcept {
    return ptr_ != nullptr;
}

template <class T>
UnqPtr<T[]>::UnqPtr() noexcept
    : ptr_(nullptr), size_(0) {
}

template <class T>
template <class U, class>
UnqPtr<T[]>::UnqPtr(U* data, int count)
    : ptr_(data), size_(count) {
    try {
        CheckArray(data, count);
    }
    catch (...) {
        delete[] data;
        throw;
    }
}

template <class T>
UnqPtr<T[]>::UnqPtr(UnqPtr<T[]>&& other) noexcept
    : ptr_(other.ptr_), size_(other.size_) {
    other.Clear();
}

template <class T>
template <class U, class>
UnqPtr<T[]>::UnqPtr(UnqPtr<U[]>&& other) noexcept
    : ptr_(other.ptr_), size_(other.size_) {
    other.Clear();
}

template <class T>
UnqPtr<T[]>& UnqPtr<T[]>::operator=(UnqPtr<T[]>&& other) noexcept {
    if (this != &other) {
        UnqPtr<T[]> incoming(std::move(other));
        Swap(incoming);
    }
    return *this;
}

template <class T>
template <class U, class>
UnqPtr<T[]>& UnqPtr<T[]>::operator=(UnqPtr<U[]>&& other) noexcept {
    UnqPtr<T[]> incoming(std::move(other));
    Swap(incoming);
    return *this;
}

template <class T>
UnqPtr<T[]>::~UnqPtr() {
    Reset();
}

template <class T>
void UnqPtr<T[]>::Clear() noexcept {
    ptr_ = nullptr;
    size_ = 0;
}

template <class T>
UnqPtr<T[]> UnqPtr<T[]>::MakeArray(int count) {
    if (count < 0)
        throw std::invalid_argument("Count cannot be negative");
    if (count == 0) return UnqPtr<T[]>();
    return UnqPtr<T[]>(new T[count](), count);
}

template <class T>
T* UnqPtr<T[]>::Get() const noexcept {
    return ptr_;
}

template <class T>
int UnqPtr<T[]>::GetSize() const noexcept {
    return size_;
}

template <class T>
T* UnqPtr<T[]>::Release() noexcept {
    T* result = ptr_;
    Clear();
    return result;
}

template <class T>
void UnqPtr<T[]>::Reset() noexcept {
    T* oldPtr = Release();
    delete[] oldPtr;
}

template <class T>
template <class U, class>
void UnqPtr<T[]>::Reset(U* data, int count) {
    if (data == ptr_) {
        if (count != size_)
            throw std::invalid_argument("Array size cannot change without a new allocation");
        return;
    }
    UnqPtr<T[]> incoming(data, count);
    Swap(incoming);
}

template <class T>
void UnqPtr<T[]>::Swap(UnqPtr<T[]>& other) noexcept {
    std::swap(ptr_, other.ptr_);
    std::swap(size_, other.size_);
}

template <class T>
void UnqPtr<T[]>::CheckIndex(int index) const {
    if (index < 0 || index >= size_)
        throw std::out_of_range("Index is out of range");
}

template <class T>
void UnqPtr<T[]>::CheckArray(const T* data, int count) {
    if (count < 0)
        throw std::invalid_argument("Count cannot be negative");
    if (data == nullptr && count > 0)
        throw std::invalid_argument("Data cannot be null");
}

template <class T>
T& UnqPtr<T[]>::operator[](int index) const {
    CheckIndex(index);
    return ptr_[index];
}

template <class T>
UnqPtr<T[]>::operator bool() const noexcept {
    return ptr_ != nullptr;
}
