#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace orrery {

// One command as the hub applied it, with the fields its changes gives.
struct Change {
    uint64_t seq = 0;
    std::string maker, method;
    Json params;
    Id scene;
};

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
