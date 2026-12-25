// What the inspector shows for one object, and what could be added to it.
#pragma once

#include "core/id.h"
#include "core/json.h"
#include "describe/describe.h"
#include "world/world.h"

#include <string>
#include <string_view>
#include <vector>

namespace orrery::editor {

// One field of one of the object's components. A field that points at something has the ID's text
// as its value, or null when it points at nothing. A world doesn't know which models exist, so an
// ID that names nothing looks the same as one that does, and the hub is the one to ask.
struct Entry {
    std::string component; // as a command names it
    std::string field;     // as a command names it
    std::string label;     // the field's name for a person
    std::string unit;      // empty for a value with none
    Field::Kind kind;
    Json value;       // a rotation is the degrees about X, Y and Z, and not its four numbers
    bool set = false; // differs from the default
};

// The object's fields, transform's first and then the other components by name. Nothing for an
// object that isn't in the world.
std::vector<Entry> entries(const World& world, Id object);

// The components the object doesn't have, by the names a command uses. With something in find, only
// those whose name holds it in any case, the ones that start with it first. Nothing for an object
// that isn't in the world.
std::vector<std::string> addable(const World& world, Id object, std::string_view find);

} // namespace orrery::editor
