#include "ShrdPtr.h"

template <class T>
ShrdPtr<T>::ShrdPtr() noexcept
    : ptr_(nullptr), master_(nullptr), referenceCount_(nullptr), deleteMaster_(nullptr) {
}

template <class T>
template <class U, class>
ShrdPtr<T>::ShrdPtr(UnqPtr<U>&& other)
    : ShrdPtr() {
    if (!other) return;

    // Обе аллокации защищены. Владение other передаётся только после
    // успешного выделения памяти для счётчика и ведущего UnqPtr.
    UnqPtr<std::size_t> count(new std::size_t(1));
    UnqPtr<UnqPtr<U>> master(new UnqPtr<U>(std::move(other)));

    ptr_ = master->Get();
    master_ = master.Release();
    referenceCount_ = count.Release();
    deleteMaster_ = &DeleteMaster<U>;
}

template <class T>
ShrdPtr<T>::ShrdPtr(const ShrdPtr<T>& other) noexcept
    : ptr_(other.ptr_), master_(other.master_),
      referenceCount_(other.referenceCount_), deleteMaster_(other.deleteMaster_) {
    if (referenceCount_ != nullptr) ++(*referenceCount_);
}

template <class T>
template <class U, class>
ShrdPtr<T>::ShrdPtr(const ShrdPtr<U>& other) noexcept
    : ptr_(other.ptr_), master_(other.master_),
      referenceCount_(other.referenceCount_), deleteMaster_(other.deleteMaster_) {
    if (referenceCount_ != nullptr) ++(*referenceCount_);
}

template <class T>
ShrdPtr<T>::ShrdPtr(ShrdPtr<T>&& other) noexcept
    : ptr_(other.ptr_), master_(other.master_),
      referenceCount_(other.referenceCount_), deleteMaster_(other.deleteMaster_) {
    other.Clear();
}

template <class T>
template <class U, class>
ShrdPtr<T>::ShrdPtr(ShrdPtr<U>&& other) noexcept
    : ptr_(other.ptr_), master_(other.master_),
      referenceCount_(other.referenceCount_), deleteMaster_(other.deleteMaster_) {
    other.Clear();
}

template <class T>
ShrdPtr<T>& ShrdPtr<T>::operator=(const ShrdPtr<T>& other) noexcept {
    if (this != &other) {
        ShrdPtr<T> incoming(other);
        Swap(incoming);
    }
    return *this;
}

template <class T>
ShrdPtr<T>& ShrdPtr<T>::operator=(ShrdPtr<T>&& other) noexcept {
    if (this != &other) {
        ShrdPtr<T> incoming(std::move(other));
        Swap(incoming);
    }
    return *this;
}

template <class T>
template <class U, class>
ShrdPtr<T>& ShrdPtr<T>::operator=(const ShrdPtr<U>& other) noexcept {
    ShrdPtr<T> incoming(other);
    Swap(incoming);
    return *this;
}

template <class T>
template <class U, class>
ShrdPtr<T>& ShrdPtr<T>::operator=(ShrdPtr<U>&& other) noexcept {
    ShrdPtr<T> incoming(std::move(other));
    Swap(incoming);
    return *this;
}

template <class T>
ShrdPtr<T>::~ShrdPtr() {
    Reset();
}

template <class T>
void ShrdPtr<T>::Clear() noexcept {
    ptr_ = nullptr;
    master_ = nullptr;
    referenceCount_ = nullptr;
    deleteMaster_ = nullptr;
}

template <class T>
template <class U>
void ShrdPtr<T>::DeleteMaster(void* master) noexcept {
    delete static_cast<UnqPtr<U>*>(master);
}

template <class T>
T* ShrdPtr<T>::Get() const noexcept {
    return ptr_;
}

template <class T>
std::size_t ShrdPtr<T>::UseCount() const noexcept {
    return referenceCount_ == nullptr ? 0 : *referenceCount_;
}

template <class T>
void ShrdPtr<T>::Reset() noexcept {
    void* oldMaster = master_;
    std::size_t* oldCount = referenceCount_;
    auto oldDeleter = deleteMaster_;
    Clear();

    if (oldCount != nullptr && --*oldCount == 0) {
        oldDeleter(oldMaster);
        delete oldCount;
    }
}

template <class T>
void ShrdPtr<T>::Swap(ShrdPtr<T>& other) noexcept {
    std::swap(ptr_, other.ptr_);
    std::swap(master_, other.master_);
    std::swap(referenceCount_, other.referenceCount_);
    std::swap(deleteMaster_, other.deleteMaster_);
}

template <class T>
T& ShrdPtr<T>::operator*() const {
    if (ptr_ == nullptr)
        throw std::logic_error("ShrdPtr is empty");
    return *ptr_;
}

template <class T>
T* ShrdPtr<T>::operator->() const {
    if (ptr_ == nullptr)
        throw std::logic_error("ShrdPtr is empty");
    return ptr_;
}

template <class T>
ShrdPtr<T>::operator bool() const noexcept {
    return ptr_ != nullptr;
}
