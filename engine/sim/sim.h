#pragma once

#include "command/command.h"
#include "core/id.h"
#include "core/json.h"
#include "core/random.h"
#include "world/world.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace orrery {

struct Event {
    uint64_t tick;
    std::string name;
    Id about;
    Json data;
};

// A world stepped in fixed ticks. Nothing here reads a clock, so the same seed, presses and edits give the same run.
// The world, the commands and the prefabs have to outlive it, and the prefabs have to be the ones the commands read: a prefab
// made during the run is added to them.
class Sim {
public:
    Sim(World& world, const Commands& commands, Prefabs& prefabs, uint64_t seed, int tickRate = 60);

    // Systems run in the order added. Throws for a name already there.
    void add(std::string name, std::function<void(Sim&)> system);
    void press(std::string_view action, double value); // held until changed
    double held(std::string_view action) const;
    void edit(Command command); // applied at the start of the next tick
    void emit(std::string name, Id about, Json data);
    void step(); // one tick

    uint64_t tick() const { return count; }
    double seconds() const { return 1.0 / tickRate; } // how long a tick is
    World& world() { return scene; }
    Random& random() { return numbers; }
    const std::vector<Event>& events() const { return log; }
    uint64_t hash() const; // the world's hash, the tick and the random state

private:
    World& scene;
    const Commands& commands;
    Prefabs& prefabs;
    Random numbers;
    int tickRate;
    uint64_t count = 0;
    std::vector<std::pair<std::string, std::function<void(Sim&)>>> systems;
    std::map<std::string, double, std::less<>> presses;
    std::vector<Command> waiting;
    std::vector<Event> log;
};

} // namespace orrery
