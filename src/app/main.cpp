#include "benchmarks/Benchmark.h"
#include "Console.h"
#include "support/Tests.h"

#include <charconv>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
    int Integer(const char* value, int minimum, int maximum) {
        int number = 0;
        const char* end = value + std::strlen(value);
        const auto parsed = std::from_chars(value, end, number);
        if (parsed.ec != std::errc() || parsed.ptr != end || number < minimum || number > maximum) {
            throw std::invalid_argument(std::string("Invalid numeric argument: ") + value);
        }
        return number;
    }

    BenchmarkOptions ParseBenchmark(int argc, char** argv) {
        BenchmarkOptions options;
        bool outputSet = false;
        bool quick = false;
        for (int i = 2; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--quick" || option == "--full") {
                quick = option == "--quick";
                options.maxObjects = quick ? 10000 : 1000000;
                options.rounds = quick ? 3 : 5;
                continue;
            }
            if (option != "--max" && option != "--rounds" &&
                option != "--memory-limit-mib" && option != "--output" && option != "--suite") {
                throw std::invalid_argument("Unknown benchmark option: " + option);
            }
            if (++i == argc) throw std::invalid_argument("Missing value for " + option);
            if (option == "--max") options.maxObjects = Integer(argv[i], 1, 100000000);
            else if (option == "--rounds") options.rounds = Integer(argv[i], 1, 30);
            else if (option == "--memory-limit-mib") options.memoryLimitMiB = Integer(argv[i], 1, 65536);
            else if (option == "--suite") {
                options.suite = argv[i];
                if (!IsBenchmarkSuite(options.suite)) {
                    throw std::invalid_argument("Unknown benchmark suite; see --bench --list");
                }
            }
            else {
                if (argv[i][0] == '\0') throw std::invalid_argument("Output directory is empty");
                options.outputDirectory = argv[i];
                outputSet = true;
            }
        }
        if (!outputSet) {
            if (quick) options.outputDirectory = "results/quick";
            if (options.suite != "all") options.outputDirectory += "/" + std::string(options.suite);
        }
        return options;
    }
}

int main(int argc, char** argv) {
    try {
        if (argc == 1) RunConsole(std::cin, std::cout);
        else if (std::strcmp(argv[1], "--help") == 0 && argc == 2) PrintHelp(std::cout);
        else if (std::strcmp(argv[1], "--play") == 0 && argc == 2) RunPlayground(std::cin, std::cout);
        else if (std::strcmp(argv[1], "--demo") == 0 && argc <= 3) {
            RunDemo(argc == 3 ? argv[2] : "all", std::cout);
        }
        else if (std::strcmp(argv[1], "--test") == 0 && argc <= 3) {
            return Test::RunAllTests(argc == 3 ? argv[2] : nullptr);
        }
        else if (std::strcmp(argv[1], "--bench") == 0) {
            if (argc == 3 && std::strcmp(argv[2], "--list") == 0) ListBenchmarks(std::cout);
            else RunBenchmark(ParseBenchmark(argc, argv), std::cout);
        }
        else {
            std::cerr << "Неизвестная команда. Справка: --help\n";
            return 2;
        }
        return 0;
    }
    catch (const std::invalid_argument& error) {
        std::cerr << "Ошибка аргументов: " << error.what() << '\n';
        return 2;
    }
    catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << '\n';
        return 1;
    }
}
