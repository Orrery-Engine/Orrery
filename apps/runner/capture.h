// A run's captures: the pictures it was asked for, taken as their ticks come.

#pragma once

#include "card.h"

#include "core/error.h"
#include "core/json.h"
#include "project/project.h"
#include "world/view.h"
#include "world/world.h"

#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace orrery::runner {

// What somebody asked to have pictured, already checked but for the camera.
struct Shots {
    std::filesystem::path file; // the whole path
    std::string camera;         // a name or an ID
    int width = 0, height = 0;
    std::set<uint64_t> ticks;
};


// What the camera of this name or ID sees, or why there's nothing to look through.
Result<View> through(const World& world, const std::string& camera);


// Takes the pictures. Nothing of the graphics card is made until the first one is due, and it's
// kept from then on. A capture only reads the world. The project and migrations have to outlive
// this.
class Captures {
public:
    Captures(Shots shots, const Project& project, const Migrations& migrations)
        : shots(std::move(shots)), project(project), migrations(migrations) {}

    // Why the camera can't be looked through, if it can't. It asks nothing of the card.
    Result<Ok> check(const World& world) const;

    // Takes the picture due at this tick into its file. Does nothing at any other tick.
    Result<Ok> take(const World& world, uint64_t tick);

    // Drops what has been taken, for a run that starts over.
    void forget() { taken.clear(); }

    // Adds gpu, captures and faults to what the run says at its end.
    void tell(Json& said) const;

private:
    struct Taken {
        std::filesystem::path file;
        uint64_t tick;
        double drawn; // in ms, from being due to the pixels being in memory
        int64_t ms;   // from being due to the file being in place
    };

    Shots shots;
    const Project& project;
    const Migrations& migrations;
    std::vector<Taken> taken;
    Card card;
};

} // namespace orrery::runner
