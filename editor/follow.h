// Where a view that follows another maker goes.
#pragma once

#include "core/json.h"
#include "core/maths.h"
#include "editor/orbit.h"

#include <optional>

namespace orrery::editor {

// Where a view following a maker heads for, or nothing when there's nowhere to go.
//
// camera is the maker's, or null for a maker with no view. It's a map of centre, a list of three
// numbers in metres, distance in metres, and turn, tilt and angle in degrees, each meaning what it
// does in an Orbit. Their angle isn't read. A camera gives their own orbit. Without one it's mine
// framed on newest, the box of the newest object in their trail that still exists, in a view with
// this angle in degrees. Which scene they're in is for the caller to check.
std::optional<Orbit> followed(const Json& camera, const Orbit& mine, const std::optional<Box>& newest, double angle);

} // namespace orrery::editor
