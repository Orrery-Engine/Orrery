#pragma once

#include "command/command.h"
#include "core/error.h"
#include "core/id.h"
#include "sim/sim.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

// What was pressed and edited while the tick count stood at one number, which is before the step to the next.
struct Frame {
    std::map<std::string, double> press;
    std::vector<Command> edits;
};

struct Replay {
    Id scene;
    uint64_t seed = 1;
    int tickRate = 60;
    uint64_t ticks = 0;
    std::map<uint64_t, Frame> frames;
    std::string hash;
    std::string start; // the hash of the world it began from
};

// Checks everything about a file but its commands, which Commands::apply checks when they're played.
Result<Replay> readReplay(std::string_view text);
// Gives back the file's text, or invalid when it would be too long for readReplay to take.
Result<std::string> writeReplay(const Replay& replay);

// The sim has to be new, made with the replay's seed and tick rate over its scene. Gives back the
// final hash, or stale with nothing stepped when the world isn't the one the recording began from.
Result<uint64_t> play(Sim& sim, const Replay& replay);

} // namespace orrery
