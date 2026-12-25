// A generated project for a benchmark to measure against.
#pragma once

#include "core/error.h"
#include "core/id.h"

#include <filesystem>
#include <vector>

namespace orrery::bench {

// A folder under the system's temporary one, deleted when this goes. Declare it ahead of whatever
// runs on it, so that it goes last.
struct Scratch {
    Scratch();
    ~Scratch();
    Scratch(const Scratch&) = delete;

    std::filesystem::path folder;
};

struct Level {
    Id scene;
    std::vector<Id> objects;
};

// Makes a project in the folder with one scene of that many objects, each a transform and a light.
Result<Level> generate(const std::filesystem::path& folder, int count);

} // namespace orrery::bench
