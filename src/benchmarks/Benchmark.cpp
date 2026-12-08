#include "Benchmark.h"
#include "diagnostics/Heap.h"
#include <smartpointers/ShrdPtr.h>
#include <smartpointers/UnqPtr.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <memory>
#include <ostream>
#include <sys/utsname.h>

#ifndef BENCHMARK_FLAGS
#define BENCHMARK_FLAGS "unspecified"
#endif

namespace {
    using Clock = std::chrono::steady_clock;
    constexpr int maxRounds = 30;
    constexpr int objectsPerRound = 10000;
    volatile std::uint64_t checksumSink = 0;

    struct Object {
        std::uint64_t first;
        std::uint64_t second;
        explicit Object(int value) : first(value), second(value) {}
    };

    struct Result {
        double createMs = 0;
        double accessMs = 0;
        double destroyMs = 0;
        std::size_t memoryBytes = 0;
        std::size_t allocations = 0;
        std::uint64_t checksum = 0;
        double TotalMs() const { return createMs + accessMs + destroyMs; }
    };

    double Milliseconds(Clock::time_point start, Clock::time_point end) {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    template <class Pointer, class Make, class Free>
    Result Measure(int count, Make make, Free release) {
        Result result;
        const int repeats = std::max(1, objectsPerRound / count);
        for (int repeat = 0; repeat < repeats; ++repeat) {
            const auto before = Heap::GetStats();
            Heap::ResetPeak();
            const auto start = Clock::now();
            auto values = UnqPtr<Pointer[]>::MakeArray(count);
            try {
                for (int i = 0; i < count; ++i) values[i] = make(i);
                // Наблюдение за массивом мешает удалить выделения как неиспользуемые.
                asm volatile("" : : "g"(values.Get()) : "memory");
                result.createMs += Milliseconds(start, Clock::now());
                const auto allocated = Heap::GetStats();
                result.memoryBytes = allocated.peakBytes - before.bytes;
                result.allocations = allocated.allocations - before.allocations;
                const auto access = Clock::now();
                result.checksum = 0;
                for (int i = 0; i < count; ++i) {
                    result.checksum += values[i]->first + values[i]->second;
                }
                checksumSink = result.checksum;
                result.accessMs += Milliseconds(access, Clock::now());
            }
            catch (...) {
                // Включая сырой вариант: при отказе освобождается уже созданный префикс.
                for (int i = 0; i < count; ++i) release(values[i]);
                throw;
            }
            const auto destroy = Clock::now();
            for (int i = 0; i < count; ++i) release(values[i]);
            values.Reset();
            result.destroyMs += Milliseconds(destroy, Clock::now());
            const auto after = Heap::GetStats();
            if (before.bytes != after.bytes || before.blocks != after.blocks) {
                throw std::runtime_error("Benchmark leaked memory");
            }
            if (result.checksum != std::uint64_t(count) * (count - 1)) {
                throw std::runtime_error("Benchmark checksum mismatch");
            }
        }
        result.createMs /= repeats;
        result.accessMs /= repeats;
        result.destroyMs /= repeats;
        return result;
    }

    Result RunRaw(int count) {
        return Measure<Object*>(count, [](int i) { return new Object(i); },
                                [](Object*& p) { delete p; p = nullptr; });
    }
    Result RunUnique(int count) {
        return Measure<UnqPtr<Object>>(count, [](int i) { return UnqPtr<Object>(new Object(i)); },
                                      [](UnqPtr<Object>& p) { p.Reset(); });
    }
    Result RunShared(int count) {
        return Measure<ShrdPtr<Object>>(count,
            [](int i) { return ShrdPtr<Object>(UnqPtr<Object>(new Object(i))); },
            [](ShrdPtr<Object>& p) { p.Reset(); });
    }
    Result RunStdUnique(int count) {
        return Measure<std::unique_ptr<Object>>(count, [](int i) { return std::make_unique<Object>(i); },
                                               [](std::unique_ptr<Object>& p) { p.reset(); });
    }
    Result RunStdShared(int count) {
        return Measure<std::shared_ptr<Object>>(count, [](int i) { return std::make_shared<Object>(i); },
                                               [](std::shared_ptr<Object>& p) { p.reset(); });
    }

    struct Method {
        const char* name;
        Result (*run)(int);
        std::size_t estimatedBytesPerObject;
    };
    // Оценки с запасом ограничивают запуск, результаты памяти берутся из Heap.
    const Method methods[] = {
        {"raw", RunRaw, 96}, {"UnqPtr", RunUnique, 112}, {"ShrdPtr", RunShared, 288},
        {"std_unique", RunStdUnique, 96}, {"std_shared", RunStdShared, 256}
    };
    constexpr int methodCount = sizeof(methods) / sizeof(methods[0]);

    void WriteEnvironment(const BenchmarkOptions& options, const std::filesystem::path& path) {
        std::ofstream file(path);
        if (!file) throw std::runtime_error("Cannot open benchmark environment file");
        file.exceptions(std::ios::badbit | std::ios::failbit);
        const std::time_t now = std::time(nullptr);
        struct utsname system{};
        uname(&system);
        file << "utc=" << std::put_time(std::gmtime(&now), "%Y-%m-%dT%H:%M:%SZ")
             << "\ncompiler=" << __VERSION__ << "\nflags=" << BENCHMARK_FLAGS
             << "\nsystem=" << system.sysname << "\nrelease=" << system.release
             << "\narchitecture=" << system.machine << "\nclock=steady_clock\nthreads=1"
             << "\nobject_bytes=" << sizeof(Object) << "\nunq_bytes=" << sizeof(UnqPtr<Object>)
             << "\nshrd_bytes=" << sizeof(ShrdPtr<Object>) << "\nrounds=" << options.rounds
             << "\nmax_objects=" << options.maxObjects << "\nmemory_limit_mib=" << options.memoryLimitMiB
             << "\nsuite=" << options.suite
             << "\nsmall_case_objects_per_round=" << objectsPerRound
             << "\nmemory=allocator usable bytes (malloc_size/malloc_usable_size), not RSS"
             << "\ntiming=allocation counters enabled; median whole round by total time"
             << "\noperations_timing=timed operation only; fixture and verification excluded"
             << "\noperations_memory=extra peak above fixture; max over batches in median round"
             << "\nstd_shared=std::make_shared (combined allocation)\n";
        file.close();
    }
}

static void RunLifecycleBenchmark(const BenchmarkOptions& options, std::ostream& output) {
    const std::filesystem::path directory(options.outputDirectory);
    std::ofstream csv(directory / "results.csv");
    if (!csv) throw std::runtime_error("Cannot open benchmark CSV");
    csv.exceptions(std::ios::badbit | std::ios::failbit);
    csv << std::setprecision(12)
        << "method,n,rounds,batches,create_ms,access_ms,destroy_ms,total_ms,min_ms,max_ms,"
           "memory_bytes,allocations,checksum,status\n";
    output << "Создание, чтение и освобождение N объектов; память блоков malloc, не RSS.\n"
           << "method           N          total_ms       memory_MiB     allocations   status\n";
    for (const Method& method : methods) (void)method.run(16);
    int completed = 0;
    int skipped = 0;
    for (int count = 1;; count = count > options.maxObjects / 10 ? options.maxObjects : count * 10) {
        Result samples[methodCount][maxRounds];
        const char* status[methodCount];
        for (int i = 0; i < methodCount; ++i) {
            const auto estimate = std::uint64_t(count) * methods[i].estimatedBytesPerObject + 4096;
            status[i] = estimate <= std::uint64_t(options.memoryLimitMiB) * 1024 * 1024
                        ? "ok" : "skipped_memory_limit";
        }
        for (int round = 0; round < options.rounds; ++round) {
            for (int offset = 0; offset < methodCount; ++offset) {
                const int i = (offset + round) % methodCount;
                if (status[i][0] != 'o') continue;
                try { samples[i][round] = methods[i].run(count); }
                catch (const std::bad_alloc&) { status[i] = "allocation_failed"; }
            }
        }
        for (int i = 0; i < methodCount; ++i) {
            Result median;
            double minimum = 0;
            double maximum = 0;
            if (status[i][0] == 'o') {
                std::sort(samples[i], samples[i] + options.rounds,
                          [](const Result& a, const Result& b) { return a.TotalMs() < b.TotalMs(); });
                median = samples[i][options.rounds / 2];
                minimum = samples[i][0].TotalMs();
                maximum = samples[i][options.rounds - 1].TotalMs();
                ++completed;
            }
            else ++skipped;
            output << std::left << std::setw(17) << methods[i].name << std::setw(11) << count
                   << std::setw(15) << median.TotalMs() << std::setw(15)
                   << double(median.memoryBytes) / (1024 * 1024) << std::setw(14)
                   << median.allocations << status[i] << '\n';
            csv << methods[i].name << ',' << count << ',' << options.rounds << ','
                << std::max(1, objectsPerRound / count) << ',' << median.createMs << ','
                << median.accessMs << ',' << median.destroyMs << ',' << median.TotalMs() << ','
                << minimum << ',' << maximum << ',' << median.memoryBytes << ','
                << median.allocations << ',' << median.checksum << ',' << status[i] << '\n';
        }
        csv.flush();
        output.flush();
        if (count == options.maxObjects) break;
    }
    csv.close();
    output << "Замеров: " << completed << ", пропусков: " << skipped
           << ". Результаты: " << (directory / "results.csv").string() << '\n';
}

void RunBenchmark(const BenchmarkOptions& options, std::ostream& output) {
    if (options.maxObjects < 1 || options.maxObjects > 100000000 ||
        options.rounds < 1 || options.rounds > maxRounds ||
        options.memoryLimitMiB < 1 || options.memoryLimitMiB > 65536 ||
        options.outputDirectory.empty() || !IsBenchmarkSuite(options.suite)) {
        throw std::invalid_argument("Invalid benchmark options");
    }
    const std::filesystem::path directory(options.outputDirectory);
    std::filesystem::create_directories(directory);
    WriteEnvironment(options, directory / "environment.txt");
    if (options.suite == "all" || options.suite == "lifecycle") RunLifecycleBenchmark(options, output);
    if (options.suite != "lifecycle") RunOperationBenchmarks(options, output);
}
