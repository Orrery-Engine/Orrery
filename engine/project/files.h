#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"
#include "describe/describe.h"
#include "project/migrate.h"
#include "world/world.h"

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

// One object as its file holds it.
struct Record {
    Id id;
    std::string name;
    Id parent; // empty at the top
    Id prefab;
    // By inner object ID, then component, then field. Empty unless prefab is set.
    Json overrides;
    std::map<std::string, Json> components; // only the fields that differ from the default
    int version = 1;
};

// A file's object with everything wrong in it, in the order it's met. The record is whole only when there are no faults.
// Otherwise it holds what could be read, and an ID that couldn't is empty.
struct Reading {
    Record record;
    std::vector<Error> faults;
};

// The parts of examine that a prefab's file is checked with too. path is what a fault calls the value.
Result<Id> identify(const Json& given, Id::Kind kind, const std::string& path);
Result<std::string> named(const Json& given);
// An object's map, already at the latest version. version is left for the caller to set.
Reading assemble(const Json& file, const Schema& schema);

Reading examine(std::string_view text, const Schema& schema, const Migrations& migrations);
// What a file holds, with every value checked, or the first fault in it. An old file is brought up to date in memory.
Result<Record> readObject(std::string_view text, const Schema& schema, const Migrations& migrations);
std::string writeObject(const Record& record);
// Puts what scene.read gives as objects into an empty world, parents first. A refusal names the
// object. It can leave the world part filled, so the caller throws that world away.
Result<Ok> fill(World& world, const Json& objects, const Migrations& migrations);

// What the object's file holds. The record is at the latest version for "object", as a world only holds objects in today's
// shape. An instance's own object gives prefab and overrides in place of components. Refuses with invalid whatever a file
// couldn't carry back, such as a NaN a system left in a component.
Result<Record> take(const World& world, Id id, const Migrations& migrations);
// The object with its values, whatever its file holds.
Result<Record> plain(const World& world, Id id, const Migrations& migrations);
Result<Record> plain(const Copy& object, const Schema& schema, const Migrations& migrations);
// The record's parent has to be in the world already. A refusal leaves the world as it was. Only a prefab puts
// objects under its instance's inner ones. A record with a prefab is refused, and goes in with the put in prefab.h.
Result<Ok> put(World& world, const Record& record);
// Each ID's level, counting from 1 at the top, or 0 for one in a loop or under one. A parent that isn't a key is the top.
struct Levels {
    std::map<Id, int> level;
    std::set<Id> looped; // the ones in a loop itself
};
Levels levels(const std::map<Id, Id>& parents);

// Parents before children, for putting one at a time. The ones at the top come first with everything under them, then the ones
// whose parent is not among the records (put may find it in the world) with everything under them. Loops come last.
std::vector<Record> ordered(std::vector<Record> records);

} // namespace orrery
