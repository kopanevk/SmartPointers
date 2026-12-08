#include "support/Tests.h"
#include <cstdint>
#include <limits>

namespace {
    void CountAllocatedBytes() {
        const auto before = Heap::GetStats();
        Heap::ResetPeak();
        void* first = ::operator new(17);
        void* second = ::operator new[](31);
        const auto allocated = Heap::GetStats();
        ::operator delete(first);
        ::operator delete[](second);
        CHECK(allocated.blocks == before.blocks + 2);
        CHECK(allocated.bytes >= before.bytes + 48);
        CHECK(allocated.peakBytes == allocated.bytes);
        CHECK(allocated.allocations == before.allocations + 2);
        CHECK(Heap::GetStats().bytes == before.bytes);
    }

    void AlignedAndZeroAllocations() {
        void* aligned = ::operator new(257, std::align_val_t(256));
        const bool correct = reinterpret_cast<std::uintptr_t>(aligned) % 256 == 0;
        ::operator delete(aligned, std::align_val_t(256));
        CHECK(correct);
        void* empty = ::operator new(0);
        CHECK(empty != nullptr);
        ::operator delete(empty);
    }

    void AllocationFailures() {
        const auto alignment = std::align_val_t(128);
        {
            Heap::Failure failure(0);
            CHECK(::operator new(8, std::nothrow) == nullptr);
        }
        {
            Heap::Failure failure(0);
            CHECK(::operator new[](8, std::nothrow) == nullptr);
        }
        {
            Heap::Failure failure(0);
            CHECK(::operator new(8, alignment, std::nothrow) == nullptr);
        }
        {
            Heap::Failure failure(0);
            CHECK(::operator new[](8, alignment, std::nothrow) == nullptr);
        }
        const auto before = Heap::GetStats();
        void* aligned = ::operator new[](8, alignment, std::nothrow);
        CHECK(aligned != nullptr);
        CHECK(reinterpret_cast<std::uintptr_t>(aligned) % 128 == 0);
        CHECK(Heap::GetStats().blocks == before.blocks + 1);
        ::operator delete[](aligned, alignment, std::nothrow);
        CHECK(Heap::GetStats().blocks == before.blocks);
        {
            Heap::Failure failure(0);
            THROWS(std::bad_alloc, ::operator new[](8));
        }
        THROWS(std::bad_alloc, ::operator new(std::numeric_limits<std::size_t>::max()));
    }
}

void Test::RunHeapTests(Runner& runner) {
    runner.Run("Heap allocated bytes, allocations and peak", CountAllocatedBytes);
    runner.Run("Heap aligned and zero-sized allocations", AlignedAndZeroAllocations);
    runner.Run("Heap failure injection, nothrow and overflow", AllocationFailures);
}
