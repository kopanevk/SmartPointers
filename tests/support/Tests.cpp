#include "Tests.h"
#include <cstring>

void Test::Observe(const void* value) {
#if defined(__GNUC__) || defined(__clang__)
    asm volatile("" : : "g"(value) : "memory");
#else
    static const void* volatile sink;
    sink = value;
#endif
}

void Test::Runner::Run(const char* name, void (*test)()) {
    const Heap::Stats before = Heap::GetStats();
    bool passed = true;
    try {
        test();
    }
    catch (const Failure& failure) {
        std::fprintf(output_, "FAIL %s: %s:%d: %s\n", name,
                     failure.file, failure.line, failure.expression);
        passed = false;
    }
    catch (const std::exception& error) {
        std::fprintf(output_, "FAIL %s: unexpected exception: %s\n", name, error.what());
        passed = false;
    }
    catch (...) {
        std::fprintf(output_, "FAIL %s: unexpected non-standard exception\n", name);
        passed = false;
    }
    const Heap::Stats after = Heap::GetStats();
    if (after.blocks != before.blocks || after.bytes != before.bytes ||
        Derived::alive != 0 || VirtualDerived::alive != 0) {
        std::fprintf(output_, "FAIL %s: blocks %zu -> %zu, bytes %zu -> %zu, alive %d/%d\n",
                     name, before.blocks, after.blocks, before.bytes, after.bytes,
                     Derived::alive, VirtualDerived::alive);
        passed = false;
    }
    if (passed) {
        ++passed_;
        std::fprintf(output_, "PASS %s\n", name);
    }
    else ++failed_;
}

int Test::Runner::Report() const {
    std::fprintf(output_, "\n%d/%d tests passed; memory balance checked after every test\n",
                 passed_, passed_ + failed_);
    return failed_ == 0 ? 0 : 1;
}

int Test::RunAllTests(const char* suite, std::FILE* output) {
    struct Suite {
        const char* name;
        void (*run)(Runner&);
    };
    const Suite suites[] = {
        {"unq", RunUnqPtrTests},
        {"array", RunUnqPtrArrayTests},
        {"shared", RunShrdPtrTests},
        {"integration", RunIntegrationTests},
        {"heap", RunHeapTests}
    };
    Runner runner(output);
    bool found = false;
    for (const Suite& current : suites) {
        if (suite != nullptr && std::strcmp(suite, current.name) != 0) continue;
        found = true;
        std::fprintf(output, "\n[%s]\n", current.name);
        current.run(runner);
    }
    if (!found) {
        std::fprintf(output, "Unknown test suite: %s\n", suite);
        return 2;
    }
    return runner.Report();
}
