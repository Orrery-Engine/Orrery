// Breaks the build on purpose, to see CI turn it away. This branch never merges.
#include <doctest/doctest.h>

TEST_CASE("a lamp that's off is reported as on, so the build fails") {
    bool on = false;
    CHECK(on);
}

TEST_CASE("a case that skips itself is named in the summary") {
    MESSAGE("skipped: it's here to be counted");
    return;
}
