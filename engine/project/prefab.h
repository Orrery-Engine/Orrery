#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"
#include "describe/describe.h"
#include "project/files.h"
#include "project/migrate.h"
#include "world/world.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

// Objects made once and placed many times, as prefabs/<id>.json holds them.
struct Prefab {
    Id id;
    std::string name;
    Id root;
    std::map<Id, Record> objects; // one tree under root, each with its name, parent and components
    int version = 1;
};

using Prefabs = std::map<Id, Prefab>; // by the prefab's ID

// A prefab's file with everything wrong in it. The prefab is whole only when there are no faults.
struct PrefabReading {
    Prefab prefab;
    std::vector<Error> faults;
};

PrefabReading examinePrefab(std::string_view text, const Schema& schema, const Migrations& migrations);
// The first fault, or the prefab brought up to date in memory.
Result<Prefab> readPrefab(std::string_view text, const Schema& schema, const Migrations& migrations);
std::string writePrefab(const Prefab& prefab);

// The ID of a prefab's object inside one instance, always the same. The root takes the instance's own ID instead.
Id derive(Id instance, Id inner);
// The IDs that the inner objects of an instance take.
std::vector<Id> derived(const Prefab& prefab, Id instance);

// Why this instance can't be placed from this prefab. It has no components of its own, and its overrides name only what the
// prefab has.
std::vector<Error> unplaceable(const Prefab& prefab, const Record& instance);
// The paths of overrides that say what the prefab already says, which the next save takes out. For an instance that can be placed.
std::vector<std::string> repeated(const Prefab& prefab, const Record& instance, const Schema& schema);

// Makes the instance's object from the prefab's root and every other object under it, then applies the overrides. The
// prefab has to be one that readPrefab accepts. A refusal leaves the world as it was.
Result<Ok> place(World& world, const Prefab& prefab, const Record& instance);
// As put does, and an instance is placed from the prefab it names.
Result<Ok> put(World& world, const Record& record, const Prefabs& prefabs);

} // namespace orrery
