#pragma once

#include <cstddef>

// Диагностика однопоточной программы. Не является частью библиотеки указателей.
namespace Heap {
    struct Stats {
        std::size_t blocks;
        std::size_t bytes;
        std::size_t allocations;
        std::size_t peakBytes;
    };

    Stats GetStats() noexcept;
    void ResetPeak() noexcept;

    class Failure {
    public:
        explicit Failure(int successfulAllocations) noexcept;
        ~Failure();
        Failure(const Failure&) = delete;
        Failure& operator=(const Failure&) = delete;

    private:
        int previous_;
    };
}
