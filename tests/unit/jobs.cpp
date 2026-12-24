#include "core/jobs.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <latch>
#include <thread>
#include <vector>

// How many of the pieces weren't run exactly once.
static size_t wrong(const std::vector<std::atomic<int>>& runs) {
    return std::ranges::count_if(runs, [](const std::atomic<int>& times) { return times != 1; });
}

TEST_CASE("work handed to the job system all gets done") {
    std::atomic<int> sum = 0;
    orrery::each(10000, [&](size_t index) { sum += int(index); });
    CHECK(sum == 49995000);
}

TEST_CASE("more threads than there are slots can hand out work at once") {
    constexpr int callers = 32, rounds = 50;
    std::latch ready(callers);
    std::atomic<size_t> missed = 0;

    std::vector<std::thread> threads;
    for (int caller = 0; caller < callers; caller++)
        threads.emplace_back([&] {
            ready.arrive_and_wait();
            for (int round = 0; round < rounds; round++) {
                std::vector<std::atomic<int>> runs(500);
                orrery::each(runs.size(), [&](size_t index) { runs[index]++; });
                missed += wrong(runs);
            }
        });
    for (auto& thread : threads) thread.join();

    CHECK(missed == 0);
}

TEST_CASE("work can hand out more work") {
    std::vector<std::atomic<int>> runs(64 * 64);
    auto nest = [&] {
        orrery::each(64, [&](size_t outer) { orrery::each(64, [&](size_t inner) { runs[outer * 64 + inner]++; }); });
    };

    nest();
    CHECK(wrong(runs) == 0);

    for (auto& times : runs) times = 0;
    std::thread(nest).join();
    CHECK(wrong(runs) == 0);
}

TEST_CASE("a count of nothing runs nothing") {
    std::atomic<int> runs = 0;
    orrery::each(0, [&](size_t) { runs++; });
    CHECK(runs == 0);
}

TEST_CASE("a thread's work is still shared out after many other threads have come and gone") {
    for (int thread = 0; thread < 64; thread++) std::thread([] { orrery::each(1, [](size_t) {}); }).join();

    // Each of the two pieces waits for the other to start, which only happens when two threads run them.
    std::atomic<int> started = 0, met = 0;
    std::thread([&] {
        orrery::each(2, [&](size_t) {
            started++;
            auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            while (started < 2 && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
            if (started == 2) met++;
        });
    }).join();

    CHECK(met == 2);
}
