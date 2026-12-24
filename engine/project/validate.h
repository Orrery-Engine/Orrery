#pragma once

#include "project/project.h"

#include <string>
#include <string_view>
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

// None of these writes anything. Problems come by file, and the same project gives the same ones in the same order.

// Every prefab whose file can be used.
Prefabs readPrefabs(const Project& project, const Schema& schema, const Migrations& migrations);
// One scene. An object with any fault but its layout is left out, and so is everything under it. An override that repeats
// the prefab's value counts as layout.
Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations);
// The same with the prefabs already read, for a caller with many scenes.
Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations, const Prefabs& prefabs);
// One topic's settings file. A project needn't have one, and then there's nothing wrong with it.
std::vector<Problem> checkSettings(const Project& project, std::string_view topic, const Migrations& migrations);
// The whole project: every scene and prefab, project.json and the settings.
std::vector<Problem> validate(const Project& project, const Schema& schema, const Migrations& migrations);

} // namespace orrery
