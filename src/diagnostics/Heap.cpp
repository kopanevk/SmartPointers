#include "Heap.h"

#include <cstdlib>
#include <limits>
#include <new>
#ifdef __APPLE__
#include <malloc/malloc.h>
#else
#include <malloc.h>
#endif

namespace {
    Heap::Stats stats{};
    int failAfter = -1;

    std::size_t AllocationSize(void* ptr) {
#ifdef __APPLE__
        return malloc_size(ptr);
#else
        return malloc_usable_size(ptr);
#endif
    }

    void* Allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t)) {
        if (failAfter == 0) {
            failAfter = -1;
            throw std::bad_alloc();
        }
        if (failAfter > 0) --failAfter;
        if (size > static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max())) {
            throw std::bad_alloc();
        }
        if (size == 0) size = 1;
        void* ptr = nullptr;
        if (alignment <= alignof(std::max_align_t)) ptr = std::malloc(size);
        else if (posix_memalign(&ptr, alignment, size) != 0) ptr = nullptr;
        if (ptr == nullptr) throw std::bad_alloc();
        ++stats.blocks;
        ++stats.allocations;
        stats.bytes += AllocationSize(ptr);
        if (stats.bytes > stats.peakBytes) stats.peakBytes = stats.bytes;
        return ptr;
    }

    void* AllocateNoThrow(std::size_t size, std::size_t alignment = alignof(std::max_align_t)) noexcept {
        try { return Allocate(size, alignment); }
        catch (const std::bad_alloc&) { return nullptr; }
    }

    void Free(void* ptr) noexcept {
        if (ptr == nullptr) return;
        --stats.blocks;
        stats.bytes -= AllocationSize(ptr);
        std::free(ptr);
    }
}

Heap::Stats Heap::GetStats() noexcept { return stats; }
void Heap::ResetPeak() noexcept { stats.peakBytes = stats.bytes; }

Heap::Failure::Failure(int successfulAllocations) noexcept : previous_(failAfter) {
    failAfter = successfulAllocations;
}
Heap::Failure::~Failure() { failAfter = previous_; }

void* operator new(std::size_t size) { return Allocate(size); }
void* operator new[](std::size_t size) { return Allocate(size); }
// Some runtimes implement nothrow new independently of the throwing overloads.
void* operator new(std::size_t size, const std::nothrow_t&) noexcept { return AllocateNoThrow(size); }
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept { return AllocateNoThrow(size); }
void operator delete(void* ptr) noexcept { Free(ptr); }
void operator delete[](void* ptr) noexcept { Free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { Free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { Free(ptr); }
void operator delete(void* ptr, const std::nothrow_t&) noexcept { Free(ptr); }
void operator delete[](void* ptr, const std::nothrow_t&) noexcept { Free(ptr); }

// Выравненные блоки проходят тот же учёт; собственного заголовка у блоков нет.
void* operator new(std::size_t size, std::align_val_t alignment) {
    return Allocate(size, static_cast<std::size_t>(alignment));
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    return Allocate(size, static_cast<std::size_t>(alignment));
}
void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
    return AllocateNoThrow(size, static_cast<std::size_t>(alignment));
}
void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept {
    return AllocateNoThrow(size, static_cast<std::size_t>(alignment));
}
void operator delete(void* ptr, std::align_val_t) noexcept { Free(ptr); }
void operator delete[](void* ptr, std::align_val_t) noexcept { Free(ptr); }
void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept { Free(ptr); }
void operator delete[](void* ptr, std::size_t, std::align_val_t) noexcept { Free(ptr); }
void operator delete(void* ptr, std::align_val_t, const std::nothrow_t&) noexcept { Free(ptr); }
void operator delete[](void* ptr, std::align_val_t, const std::nothrow_t&) noexcept { Free(ptr); }
