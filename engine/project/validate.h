#pragma once

#include "project/project.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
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

// A fault Project found in a folder or at a link, whose path is that place and becomes the file.
Problem folderProblem(Error fault);

// What a scene's files hold.
struct Loaded {
    std::vector<Record> records; // by ID, every object that can go into a world with its parents
    std::vector<Problem> problems;
    std::map<Id, uint64_t> hashes; // of the bytes each record was read from
};

// One object's file, as far as it could be read. Not called Object, which world.cpp has in this namespace.
struct Entry {
    std::string file;
    Id name; // the ID the file is named by, or empty
    std::optional<Reading> reading;
    bool gone = false, canonical = true;
    // For an instance. Whether its prefab takes it, how many levels it then takes up, and the IDs its inner objects get.
    bool placeable = true;
    int height = 1;
    std::vector<Id> derived;
    std::vector<Problem> problems;
    uint64_t hash = 0; // of the bytes reading is of

    // The ID it says it has, or failing that the one it's named by.
    Id claim() const { return reading && reading->record.id ? reading->record.id : name; }
    Id parent() const { return reading ? reading->record.parent : Id{}; }
};

// The checks on one object's file, though not those that need its prefab. path is from the root, and
// text is what the caller read there, or the refusal it got. The caller reads, as only it knows
// whether links on the way have been asked about.
Entry checkObject(const std::filesystem::path& path, const Result<std::string>& text, const Schema& schema, const Migrations& migrations);
// Holds an instance to its prefab, adding what's wrong to object and noting what its inner objects take.
void fit(const Project& project, Entry& object, const Prefabs& prefabs, const Schema& schema);
// The checks on a prefab's file, and on project.json, a scene.json or a settings file.
void checkPrefab(const Project& project, const std::filesystem::path& path, const Schema& schema, const Migrations& migrations,
                 std::vector<Problem>& problems);
void checkDocument(const Project& project, const Project::Document& document, const Migrations& migrations, std::vector<Problem>& problems);

// None of these writes anything. Problems come by file, and the same project gives the same ones in the same order.

// Every prefab whose file can be used.
Prefabs readPrefabs(const Project& project, const Schema& schema, const Migrations& migrations);
// One scene. An object with any fault but its layout is left out, and so is everything under it. An override that repeats
// the prefab's value counts as layout. So is being left by a stopped prefab.create, as somebody may
// have worked on the file since.
Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations);
// The same with the prefabs already read, for a caller with many scenes.
Loaded gather(const Project& project, Id scene, const Schema& schema, const Migrations& migrations, const Prefabs& prefabs);
// One topic's settings file. A project needn't have one, and then there's nothing wrong with it.
std::vector<Problem> checkSettings(const Project& project, std::string_view topic, const Migrations& migrations);
// The whole project: every scene and prefab, project.json and the settings.
std::vector<Problem> validate(const Project& project, const Schema& schema, const Migrations& migrations);

} // namespace orrery
