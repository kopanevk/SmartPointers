#pragma once

#include <cstddef>
#include <stdexcept>
#include <type_traits>
#include <utility>

template <class T>
class UnqPtr {
    static_assert(std::is_object<T>::value && !std::is_array<T>::value,
                  "Use UnqPtr<T[]> for arrays");

    template <class U>
    friend class UnqPtr;


public:
    UnqPtr() noexcept;

    UnqPtr(const UnqPtr<T>& other) = delete;
    UnqPtr<T>& operator=(const UnqPtr<T>& other) = delete;

    UnqPtr(UnqPtr<T>&& other) noexcept;
    UnqPtr<T>& operator=(UnqPtr<T>&& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    UnqPtr(UnqPtr<U>&& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U*, T*>::value>>
    UnqPtr<T>& operator=(UnqPtr<U>&& other) noexcept;
    ~UnqPtr();

    T* Get() const noexcept;
    T* Release() noexcept;
    void Reset() noexcept;

    void Swap(UnqPtr<T>& other) noexcept;
    T& operator*() const;
    T* operator->() const;
    explicit operator bool() const noexcept;

    template <class... Args>
    static UnqPtr<T> Make(Args&&... args);

private:
    template <class U, class = std::enable_if_t<
        std::is_convertible<U*, T*>::value &&
        std::is_convertible<U*, const void*>::value>>
    explicit UnqPtr(U* ptr) noexcept;

    T* ptr_; // для доступа
    // Исходный адрес сохраняется даже при смещении указателя к базовому классу.
    // const позволяет владеть также объектами const T без снятия константности.
    const void* owned_;
    void (*deleter_)(const void*) noexcept;

    void Clear() noexcept;

    template <class U>
    static void DeleteObject(const void* ptr) noexcept;
};

template <class T>
class UnqPtr<T[]> {
    template <class U> friend class UnqPtr;

public:
    UnqPtr() noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U(*)[], T(*)[]>::value>>
    UnqPtr(U* data, int count);

    UnqPtr(const UnqPtr<T[]>& other) = delete;
    UnqPtr<T[]>& operator=(const UnqPtr<T[]>& other) = delete;

    UnqPtr(UnqPtr<T[]>&& other) noexcept;
    UnqPtr<T[]>& operator=(UnqPtr<T[]>&& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U(*)[], T(*)[]>::value>>
    UnqPtr(UnqPtr<U[]>&& other) noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U(*)[], T(*)[]>::value>>
    UnqPtr<T[]>& operator=(UnqPtr<U[]>&& other) noexcept;

    ~UnqPtr();

    static UnqPtr<T[]> MakeArray(int count);
    T* Get() const noexcept;
    int GetSize() const noexcept;
    T* Release() noexcept;
    void Reset() noexcept;

    template <class U, class = std::enable_if_t<std::is_convertible<U(*)[], T(*)[]>::value>>
    void Reset(U* data, int count);

    void Swap(UnqPtr<T[]>& other) noexcept;
    T& operator[](int index) const;
    explicit operator bool() const noexcept;

private:
    T* ptr_;
    int size_;

    void Clear() noexcept;
    void CheckIndex(int index) const;
    static void CheckArray(const T* data, int count);
};

template <class T>
UnqPtr<T> MakeUnq(const T& value);

template <class T, class... Args>
UnqPtr<T> MakeUnq(Args&&... args);

#include "UnqPtr.tpp"
