#include "Tests.h"

int main(int argc, char** argv) {
    if (argc > 2) return 2;
    return Test::RunAllTests(argc == 2 ? argv[1] : nullptr);
}
