#include "project/settings.h"

namespace orrery {

// Ticks a second. A tick of a millisecond is already far finer than the design's 60, so more than this is a typing mistake.
constexpr int fastest = 1000;

std::vector<Field> fields(std::string_view topic) {
    if (topic != "simulation") return {};

    struct Simulation {
        int64_t seed = 1;
        int tickRate = 60;
    };
    auto tickRate = field("tickRate", &Simulation::tickRate);
    tickRate.least = 1;
    tickRate.most = fastest;
    return {field("seed", &Simulation::seed), tickRate};
}

} // namespace orrery
