#pragma once

#include "UnqPtr.h"

template <class T>
class ShrdPtr {
    static_assert(std::is_object<T>::value && !std::is_array<T>::value,
                  "ShrdPtr manages a single object; use UnqPtr<T[]> for arrays");

    template <class U>
    friend class ShrdPtr;

public:
    ShrdPtr() noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    ShrdPtr(UnqPtr<U>&& other);

    ShrdPtr(const ShrdPtr<T>& other) noexcept;
    ShrdPtr(ShrdPtr<T>&& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    ShrdPtr(const ShrdPtr<U>& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    ShrdPtr(ShrdPtr<U>&& other) noexcept;

    ShrdPtr<T>& operator=(const ShrdPtr<T>& other) noexcept;
    ShrdPtr<T>& operator=(ShrdPtr<T>&& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    ShrdPtr<T>& operator=(const ShrdPtr<U>& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    ShrdPtr<T>& operator=(ShrdPtr<U>&& other) noexcept;

    ~ShrdPtr();

    T* Get() const noexcept;
    std::size_t UseCount() const noexcept;
    void Reset() noexcept;
    void Swap(ShrdPtr<T>& other) noexcept;
    T& operator*() const;
    T* operator->() const;
    explicit operator bool() const noexcept;

private:
    T* ptr_;
    // master_ указывает на UnqPtr<U>, а не на сам управляемый объект.
    // Стирание типа сохраняет одного владельца при преобразовании U* к T*.
    void* master_;
    std::size_t* referenceCount_;
    void (*deleteMaster_)(void*) noexcept;

    void Clear() noexcept;

    template <class U>
    static void DeleteMaster(void* master) noexcept;
};

#include "ShrdPtr.tpp"
