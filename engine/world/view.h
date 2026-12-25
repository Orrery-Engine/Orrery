// What a camera sees, and the ray through a point of its picture.

#pragma once

#include "core/error.h"
#include "core/id.h"
#include "core/maths.h"
#include "world/world.h"

namespace orrery {

// A camera where it stands in the world. angle is the height of the view in degrees, nearest and
// farthest are in metres, and exposure is EV100.
struct View {
    Vec3 position;
    Quat rotation;
    double angle = 60, nearest = 0.1, farthest = 1000, exposure = 5;
};

// What this object's camera sees. Refuses an object that isn't there or has no camera, and a camera
// whose farthest isn't beyond its nearest.
Result<View> view(const World& world, Id camera);

// The ray through a point of the picture. x and y go from 0 to 1 from the top left, and aspect is
// the picture's width over its height.
Ray through(const View& view, double x, double y, double aspect);

} // namespace orrery
