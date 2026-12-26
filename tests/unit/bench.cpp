// The arithmetic behind orrery bench. No benchmark is run here, and nothing fails on a clock.

#include "bench/bench.h"

#include <doctest/doctest.h>

using namespace orrery::bench;

TEST_CASE("the median of an odd number of times is the middle one") { CHECK(median({5, 1, 3}) == 3); }

TEST_CASE("the median of an even number of times is halfway between the middle two") { CHECK(median({4, 1, 10, 2}) == 3); }

TEST_CASE("the 99th percentile of 200 times is the 198th smallest") {
    std::vector<double> times;
    for (int each = 200; each > 0; each--) {
        times.push_back(each);
    }

    CHECK(percentile(times, 99) == 198);
}

TEST_CASE("the 99th percentile of a few times is the largest") { CHECK(percentile({2, 9, 4}, 99) == 9); }

TEST_CASE("only captures taken while the other runner was capturing count for two at once") {
    // The other's captures end from 10 s to 20 s. Each of these says its place in its drawn.
    std::vector<Shot> other = {{5, 10, 0}, {19, 20, 0}};
    std::vector<Shot> own = {{11, 12, 1}, {9, 11, 2}, {10, 11, 3}, {19, 20, 4}, {19.5, 21, 5}};

    CHECK(shared(own, other) == std::vector<double>{3, 4});
}

TEST_CASE("a figure over its budget fails the benchmark") {
    CHECK_FALSE(meets({{"median", 0.5}, {"p99", 16.7}}, {{"median", 1}, {"p99", 16.6}}));
}

TEST_CASE("a figure exactly on its budget passes") { CHECK(meets({{"median", 1}}, {{"median", 1}})); }

TEST_CASE("a figure with no budget never fails a benchmark") { CHECK(meets({{"median", 1}, {"eightMedian", 900}}, {{"median", 1}})); }
