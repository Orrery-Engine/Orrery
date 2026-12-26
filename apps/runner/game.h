// One start of a scene's game and the run over it.

#pragma once

#include "command/command.h"
#include "core/error.h"
#include "core/id.h"
#include "link/link.h"
#include "project/validate.h"
#include "sim/replay.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace orrery::runner {

// One start of a scene and the run over it. A linked run that starts over throws this away and makes another.
struct Game {
    Schema schema;
    Prefabs prefabs;
    Commands commands;
    World world{schema};
    Sim sim;
    Replay recording; // or, for a replay, what's being played
    std::vector<Problem> problems;
    std::optional<uint64_t> seq; // the hub's, that a linked run started from

    Game(const Migrations& migrations, Replay replay, int tickRate)
        : commands(schema, migrations, prefabs), sim(world, commands, prefabs, replay.seed, tickRate), recording(std::move(replay)) {}
};


// The ID of the scene that goes by this name or ID, or why there isn't one. It has the same rule and
// words as the hub's, so that a scene goes by the same name in both.
Result<Id> named(const Project& project, const std::string& scene, const Migrations& migrations);


// Gives back a game over the scene's files, for a run with no hub and for a replay.
Result<std::unique_ptr<Game>> load(const Project& project, Replay replay, bool sampled, const Migrations& migrations);


// Gives back a game over the scene as the hub holds it, with what the hub couldn't load listed in its problems. No scene,
// object or prefab file is read.
Result<std::unique_ptr<Game>> join(const Project& project, Replay replay, bool sampled, const Start& from,
                                   const std::vector<Problem>& unloaded, const Migrations& migrations);

} // namespace orrery::runner
