// What the scene tree lists for a world.
#pragma once

#include "core/id.h"
#include "world/world.h"

#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace orrery::editor {

struct Row {
    Id id;
    std::string name;
    std::string icon;   // a Phosphor name
    int depth = 0;      // 0 at the top
    bool holds = false; // has objects under it in the world, listed or not
    bool shut = false;  // what it holds isn't listed
};

// The rows in tree order, siblings by name without regard to case and then by ID. An object in
// shut hides what's under it. With something in find, shut is ignored, and the rows are the objects
// whose name holds it, in any case, with everything they sit under.
std::vector<Row> rows(const World& world, const std::set<Id>& shut, std::string_view find);

} // namespace orrery::editor
