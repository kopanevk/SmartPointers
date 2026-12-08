#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>
#include <string_view>

struct BenchmarkOptions {
    int maxObjects = 1000000;
    int rounds = 5;
    std::size_t memoryLimitMiB = 512;
    std::string outputDirectory = "results/full";
    std::string_view suite = "all";
};

bool IsBenchmarkSuite(std::string_view suite);
void ListBenchmarks(std::ostream& output);
void RunBenchmark(const BenchmarkOptions& options, std::ostream& output);
void RunOperationBenchmarks(const BenchmarkOptions& options, std::ostream& output);
