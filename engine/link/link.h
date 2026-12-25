#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace orrery {

// One command as the hub applied it, with the fields its changes gives.
struct Change {
    uint64_t seq = 0;
    std::string maker, method;
    Json params;
    Id scene;
    double at = 0; // seconds since 1970. It steps back if the clock is set, so order by seq.
    Json replaced; // what it took from other makers, each with by, object, path and value, or null
};

// A scene whole, as the hub held it at seq.
struct Start {
    Id scene;
    uint64_t seq = 0;
    std::string hash;
    Json objects; // as scene.read gives them, for fill
};

// Reads a scene from the hub, by ID or name. A link from the seq it gives misses nothing after it.
// A refusal comes back as the hub gave it.
Result<Start> start(
    int port,
    std::string_view token,
    const std::string& maker,
    std::string_view scene
);

// What a change means to somebody holding one scene: apply it to the world, leave it, or call
// start again.
enum class Reach { world, elsewhere, restart };
Reach reach(const Change& change, Id scene);

// Follows what a hub applies, on a thread of its own, so that whoever takes the changes never waits on the hub.
class Link {
public:
    // maker is who the hub hears from, and changes after since are the ones wanted.
    Link(int port, std::string token, uint64_t since, std::string maker);

    // What arrived since the last call, in seq order. When the link is lost, what arrived before that comes first, and every
    // call after it gives why. A lost link stays lost: load the project again and make a new one.
    Result<std::vector<Change>> take();

private:
    void follow(std::stop_token stop, uint64_t since);

    const int port;
    const std::string token, maker;

    std::mutex guard; // over arrived and lost
    std::condition_variable_any pause;
    std::vector<Change> arrived;
    std::optional<Error> lost;
    std::jthread thread; // last, so that it's stopped and joined before anything it uses goes
};

} // namespace orrery
