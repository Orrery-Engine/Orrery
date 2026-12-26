// The arithmetic over what was measured.

#include "bench/bench.h"

#include <algorithm>

namespace orrery::bench {

// The middle time.
double median(std::vector<double> times) {
    std::ranges::sort(times);

    size_t count = times.size();
    return (times[(count - 1) / 2] + times[count / 2]) / 2;
}


// The time at that rank.
double percentile(std::vector<double> times, int percent) {
    std::ranges::sort(times);

    // Rounded up, in whole numbers so that 99 in 100 of 10,000 is exactly the 9,900th.
    size_t rank = (times.size() * percent + 99) / 100;
    return times[rank - 1];
}


// The captures of one run that the other's overlap.
std::vector<double> shared(const std::vector<Shot>& own, const std::vector<Shot>& other) {
    std::vector<double> drawn;

    // The first of a run has the card being opened in it, so it's never counted.
    for (size_t each = 1; each < own.size(); each++) {
        if (own[each].from >= other.front().to && own[each].to <= other.back().to) {
            drawn.push_back(own[each].drawn);
        }
    }

    return drawn;
}


// Whether it's within budget. A figure with no budget is only reported.
bool meets(const Figures& measured, const Figures& budgets) {
    for (const auto& [name, budget] : budgets) {
        if (measured.at(name) > budget) {
            return false;
        }
    }

    return true;
}

} // namespace orrery::bench
