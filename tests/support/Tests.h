#pragma once

#include "diagnostics/Heap.h"
#include <cstdio>
#include <initializer_list>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <typeinfo>
#include <utility>

namespace Test {
    struct Failure {
        const char* expression;
        const char* file;
        int line;
    };

    inline void Check(bool condition, const char* expression, const char* file, int line) {
        if (!condition) throw Failure{expression, file, line};
    }

    template <class Exception, class Action>
    void Throws(Action action, const char* file, int line) {
        try { action(); }
        catch (const Exception& error) {
            if (typeid(error) == typeid(Exception)) return;
            throw Failure{"Unexpected exception subtype", file, line};
        }
        throw Failure{"Expected exception was not thrown", file, line};
    }

    struct Left { int left = 1; };
    struct Right { int right = 2; };
    struct Derived : Left, Right {
        static inline int alive = 0;
        Derived() { ++alive; }
        ~Derived() { --alive; }
    };

    struct VirtualBase { int value = 3; };
    struct VirtualDerived : virtual VirtualBase {
        static inline int alive = 0;
        VirtualDerived() { ++alive; }
        ~VirtualDerived() { --alive; }
    };

    struct alignas(128) Aligned {
        int value = 0;
    };

    struct NonCopyable {
        NonCopyable() = default;
        NonCopyable(const NonCopyable&) = delete;
    };

    struct PrivateDerived : private Right {};
    struct BranchA : Right {};
    struct BranchB : Right {};
    struct AmbiguousDerived : BranchA, BranchB {};


    class Runner {
    public:
        explicit Runner(std::FILE* output = stdout) : output_(output), passed_(0), failed_(0) {}
        void Run(const char* name, void (*test)());
        int Report() const;
    private:
        std::FILE* output_;
        int passed_;
        int failed_;
    };

    int RunAllTests(const char* suite = nullptr, std::FILE* output = stdout);
    void Observe(const void* value);
    void RunUnqPtrTests(Runner& runner);
    void RunUnqPtrArrayTests(Runner& runner);
    void RunShrdPtrTests(Runner& runner);
    void RunIntegrationTests(Runner& runner);
    void RunHeapTests(Runner& runner);
}

#define CHECK(expression) Test::Check(bool(expression), #expression, __FILE__, __LINE__)
#define THROWS(exception, expression) Test::Throws<exception>([&] { (void)(expression); }, __FILE__, __LINE__)
