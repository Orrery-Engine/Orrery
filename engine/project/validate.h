#pragma once

#include "project/project.h"

#include <string>
#include <vector>

namespace orrery {

// One thing wrong with a project.
struct Problem {
    std::string file; // from the root, with forward slashes
    int line = 0;     // only for text that doesn't parse
    std::string code, path, detail;
};

// What a scene's files hold.
struct Loaded {
    std::vector<Record> records; // by ID, every object that can go into a world with its parents
    std::vector<Problem> problems;
};

// Neither of these writes anything. Problems come by file, and the same project gives the same ones in the same order.

// One scene. An object with any fault but its layout is left out, and so is everything under it.
Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations);
// The whole project: every scene, project.json and the settings.
std::vector<Problem> validate(const Project& project, const Schema& schema, const Migrations& migrations);

} // namespace orrery
