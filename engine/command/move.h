// What object.move changes in an object's transform.
#pragma once

#include "core/error.h"
#include "core/json.h"
#include "world/world.h"

namespace orrery {

// The parts of the transform that an object.move with these params would change, by name, or why
// it's refused. A loop or a chain too deep is left for World::reparent to refuse.
Result<Json::Map> movedParts(const World& world, const Json& params);

} // namespace orrery
