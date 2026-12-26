// The one main, which every test program is linked with.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <iostream>

int main(int count, char** arguments) {
    int failed = doctest::Context(count, arguments).run();

    // doctest doesn't flush what --count prints. The window's thread is still running when a program
    // that asked for a window ends, and what's left was then lost one time in ten, with an exit code of 0.
    std::cout << std::flush;

    return failed;
}
