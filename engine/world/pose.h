// Where an object is in the world, through all its parents.

#pragma once

#include "core/maths.h"
#include "describe/builtin.h"
#include "world/world.h"

namespace orrery {

// The matrix that scales, then turns, then moves, as the transform says.
Mat4 local(const Transform& transform);

// The object in the world, through every parent. An object with no transform adds nothing. Throws
// for an ID that isn't in the world, as World::name does.
Mat4 pose(const World& world, Id id);

// The transform that gives this pose under that parent, or at the top for an empty parent. Skew is
// dropped, as a transform can't hold it.
Transform under(const World& world, Id parent, const Mat4& wanted);

} // namespace orrery
