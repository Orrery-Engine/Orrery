#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/json.h"
#include "core/random.h"
#include "describe/describe.h"
#include "project/files.h"
#include "project/migrate.h"
#include "project/prefab.h"
#include "world/world.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

struct Command {
    std::string method;
    Json params;
    std::string maker;
};

// What a command changed, as finely as the hub needs to tell whether an undo would throw away somebody else's work.
// path takes one of three shapes:
//   ""                                       the whole object, for a create and for each object a delete takes
//   "light"                                  one component and all its fields, for object.add and object.remove
//   "name", "parent" or "light.lumens"       one value, for object.set
struct Touch {
    Id object;
    std::string path;
};

struct Applied {
    Json result = Json::Map();
    // Applying these in order, one at a time, undoes the command. Each carries its maker.
    std::vector<Command> inverse;
    std::vector<Touch> touched;
    std::vector<Id> saved, erased; // object files to write and to remove
    std::vector<Id> unfiled;       // objects inside an instance that went, which had no file
    std::optional<Prefab> prefab;  // a new one, whose file has to be written before the object files
};

// The object.create that would make this object. It has no maker yet, and an instance's overrides aren't in it.
Command recreate(const Record& record);
// The object.set commands that put an instance's overrides in, after its create. root is the ID its own object has in the
// prefab. They have no maker yet.
std::vector<Command> restoring(const Record& instance, Id root);

// The one way a world is changed. The schema, the migrations and the prefabs have to outlive this, and a world given to
// apply has to be made from the same schema.
class Commands {
public:
    Commands(const Schema& schema, const Migrations& migrations); // with no prefabs to place
    Commands(const Schema& schema, const Migrations& migrations, const Prefabs& prefabs);

    // No file or network access. A refusal leaves the world as it was.
    Result<Applied> apply(World& world, const Command& command, Random& ids) const;
    // With no params, every method with a note and every component's name. With method, that one's params, and with
    // component, its schema. Null for a method or component that doesn't exist.
    Json describe(const Json& params) const;
    bool writes(std::string_view method) const; // false for a method that doesn't exist

private:
    const Schema& schema;
    const Migrations& migrations;
    const Prefabs& prefabs;
};

} // namespace orrery
