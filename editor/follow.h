// Where a view that follows another maker goes.
#pragma once

#include "core/maths.h"
#include "editor/orbit.h"
#include "hub/presence.h"

#include <optional>

namespace orrery::editor {

// Where a view following this maker heads for, or nothing when there's nowhere to go. A maker with
// a camera gives their own orbit. One without gets mine framed on newest, the box of the newest
// object in their trail that still exists, in a view with this angle in degrees. It doesn't look at
// which scene the maker is in.
std::optional<Orbit> followed(const Sighting& maker, const Orbit& mine, const std::optional<Box>& newest, double angle);

} // namespace orrery::editor
