CXX = c++
PYTHON = python3
INCLUDES = -Iinclude -Isrc -Itests
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -g
RELEASE_FLAGS = $(CXXFLAGS) -O2
SANITIZER_FLAGS = $(CXXFLAGS) -O1 -fno-sanitize-recover=all -fno-omit-frame-pointer

# macOS 26.4+ needs the dyld fix in LLVM's ASan runtime (22.1.3 and later).
ifeq ($(shell uname -s),Darwin)
ASAN_BREW_CXX := $(firstword $(wildcard /opt/homebrew/opt/llvm@22/bin/clang++ /usr/local/opt/llvm@22/bin/clang++))
endif
ifeq ($(origin CXX),command line)
ASAN_CXX ?= $(CXX)
endif
ASAN_CXX ?= $(or $(ASAN_BREW_CXX),$(CXX))

PUBLIC_HEADERS = $(wildcard include/smartpointers/*.h include/smartpointers/containers/*.h)
TEMPLATES = $(wildcard include/smartpointers/*.tpp include/smartpointers/containers/*.tpp)
HEADERS = $(PUBLIC_HEADERS) $(TEMPLATES) $(wildcard src/*/*.h tests/support/*.h)
TEST_SOURCES = $(wildcard tests/unit/*.cpp tests/integration/*.cpp) tests/support/Tests.cpp
APP_SOURCES = $(wildcard src/app/*.cpp src/benchmarks/*.cpp src/diagnostics/*.cpp) $(TEST_SOURCES)
TEST_PROGRAM = tests/support/main.cpp $(TEST_SOURCES) src/diagnostics/Heap.cpp
APP_TESTS = tests/integration/ApplicationTests.py
BENCH_SCRIPTS = scripts/benchmarks
RESULTS ?=
FULL_RESULTS = $(or $(RESULTS),results/full)
QUICK_RESULTS = $(if $(RESULTS),$(RESULTS)/quick,results/quick)
BENCH_ROUNDS = 3
BENCH_TIMEOUT = 30
LLVM_COV = xcrun llvm-cov
LLVM_PROFDATA = xcrun llvm-profdata
COVERAGE_FILES = include/smartpointers/UnqPtr.tpp include/smartpointers/ShrdPtr.tpp

.PHONY: all run test check-headers check-console ubsan asan leaks leaks-play coverage bench bench-quick \
	bench-commands bench-tools bench-profiles plots clean FORCE_ASAN_TOOLCHAIN

all: build/smart-pointers build/tests

build:
	mkdir -p build

build/smart-pointers: $(APP_SOURCES) $(HEADERS) Makefile | build
	$(CXX) $(INCLUDES) $(CPPFLAGS) $(RELEASE_FLAGS) -DBENCHMARK_FLAGS='"$(RELEASE_FLAGS)"' $(APP_SOURCES) -o $@

build/tests: $(TEST_PROGRAM) $(HEADERS) Makefile | build
	$(CXX) $(INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -O1 $(TEST_PROGRAM) -o $@

build/tests-ubsan: $(TEST_PROGRAM) $(HEADERS) Makefile | build
	$(CXX) $(INCLUDES) $(CPPFLAGS) $(SANITIZER_FLAGS) -fsanitize=undefined $(TEST_PROGRAM) -o $@

build/asan-toolchain: FORCE_ASAN_TOOLCHAIN | build
	@set -e; temp=$$(mktemp "$@.XXXXXX"); trap 'rm -f "$$temp"' EXIT; \
		{ printf '%s\n' "$(ASAN_CXX)"; $(ASAN_CXX) --version; } > "$$temp"; \
		cmp -s "$$temp" "$@" || mv -f "$$temp" "$@"

build/tests-asan: $(TEST_PROGRAM) $(HEADERS) Makefile build/asan-toolchain | build
	$(ASAN_CXX) $(INCLUDES) $(CPPFLAGS) $(SANITIZER_FLAGS) -fsanitize=address,undefined $(TEST_PROGRAM) -o $@

build/tests-coverage: $(TEST_PROGRAM) $(HEADERS) Makefile | build
	$(CXX) $(INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -O0 -fprofile-instr-generate -fcoverage-mapping $(TEST_PROGRAM) -o $@

build/smart-pointers-ubsan: $(APP_SOURCES) $(HEADERS) Makefile | build
	$(CXX) $(INCLUDES) $(CPPFLAGS) $(SANITIZER_FLAGS) -fsanitize=undefined -DBENCHMARK_FLAGS='"UBSan validation build"' $(APP_SOURCES) -o $@

build/smart-pointers-asan: $(APP_SOURCES) $(HEADERS) Makefile build/asan-toolchain | build
	$(ASAN_CXX) $(INCLUDES) $(CPPFLAGS) $(SANITIZER_FLAGS) -fsanitize=address,undefined -DBENCHMARK_FLAGS='"ASan validation build"' $(APP_SOURCES) -o $@

check-headers:
	@set -e; for header in $(filter %.h,$(HEADERS)); do \
		printf '#include "%s"\n' "$$header" | $(CXX) -I. $(INCLUDES) $(CPPFLAGS) $(CXXFLAGS) -x c++ -fsyntax-only -; \
	done

run: build/smart-pointers
	./build/smart-pointers

test: check-headers build/tests check-console
	./build/tests

check-console: build/smart-pointers
	$(PYTHON) $(APP_TESTS) ./build/smart-pointers

ubsan: check-headers build/tests-ubsan build/smart-pointers-ubsan
	./build/tests-ubsan
	$(PYTHON) $(APP_TESTS) ./build/smart-pointers-ubsan

asan: check-headers build/tests-asan build/smart-pointers-asan
	$(PYTHON) scripts/diagnostics/run_asan_tests.py ./build/tests-asan
	$(PYTHON) $(APP_TESTS) ./build/smart-pointers-asan
ifneq ($(wildcard $(dir $(ASAN_CXX))llvm-symbolizer),)
asan: export ASAN_SYMBOLIZER_PATH ?= $(dir $(ASAN_CXX))llvm-symbolizer
endif

# macOS: use ordinary binaries. Keep test exit codes checked by `test`, not by leaks.
leaks: test
	MallocScribble=1 /usr/bin/leaks --noContent --atExit -- ./build/tests
	MallocScribble=1 /usr/bin/leaks --noContent --atExit -- ./build/smart-pointers --demo all

leaks-play: build/smart-pointers
	MallocScribble=1 /usr/bin/leaks --noContent --atExit -- ./build/smart-pointers --play

coverage: build/tests-coverage
	LLVM_PROFILE_FILE=build/tests.profraw ./build/tests-coverage
	$(LLVM_PROFDATA) merge -sparse build/tests.profraw -o build/tests.profdata
	$(LLVM_COV) report ./build/tests-coverage -instr-profile=build/tests.profdata $(COVERAGE_FILES)
	rm -rf build/coverage
	$(LLVM_COV) show ./build/tests-coverage -instr-profile=build/tests.profdata $(COVERAGE_FILES) -format=html -output-dir=build/coverage -show-branches=count

bench: build/smart-pointers
	./build/smart-pointers --bench --full --output "$(FULL_RESULTS)"

bench-quick: build/smart-pointers
	./build/smart-pointers --bench --quick --output "$(QUICK_RESULTS)"

bench-commands: all
	$(PYTHON) $(BENCH_SCRIPTS)/bench_commands.py commands --output "$(FULL_RESULTS)" --rounds $(BENCH_ROUNDS) --timeout $(BENCH_TIMEOUT)

bench-tools: all build/tests-ubsan build/tests-asan build/tests-coverage build/smart-pointers-ubsan build/smart-pointers-asan
	$(PYTHON) $(BENCH_SCRIPTS)/bench_commands.py tools --output "$(FULL_RESULTS)" --rounds $(BENCH_ROUNDS) --timeout $(BENCH_TIMEOUT)

bench-profiles: build/smart-pointers
	$(PYTHON) $(BENCH_SCRIPTS)/bench_commands.py profiles --output "$(FULL_RESULTS)" --rounds $(BENCH_ROUNDS) --timeout $(BENCH_TIMEOUT)

plots:
	$(PYTHON) $(BENCH_SCRIPTS)/plot.py "$(FULL_RESULTS)"

clean:
	rm -rf build
