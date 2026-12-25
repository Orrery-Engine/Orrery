// What a camera sees, and the ray through a point of its picture.

#include "world/view.h"

#include "describe/builtin.h"
#include "world/pose.h"

#include <cmath>

namespace orrery {

// What this object's camera sees, or why it can't be looked through.
Result<View> view(const World& world, Id camera) {
    if (!world.has(camera)) {
        return Error{"notFound", "camera", "No object has that ID. It may have been deleted.", "", camera.text()};
    }

    const Camera* held = world.read<Camera>(camera);
    if (!held) {
        return Error{"mismatch", "camera", "That object has no camera. Add one, or pick an object that has one.", "an object with a camera",
                     camera.text()};
    }

    // Asked this way round so that a NaN is refused too, as every comparison with one is false.
    bool beyond = held->farthest > held->nearest;
    if (!beyond) {
        return Error{"range", "camera.farthest", "The camera's farthest has to be beyond its nearest. Raise farthest or lower nearest.",
                     "more than camera.nearest", ""};
    }

    Transform placed = under(world, Id{}, pose(world, camera));
    auto [x, y, z] = placed.position;
    auto [turnX, turnY, turnZ, turnW] = placed.rotation;

    return View{{x, y, z}, {turnX, turnY, turnZ, turnW}, held->angle, held->nearest, held->farthest, held->exposure};
}


// The ray from the camera through a point of its picture.
Ray through(const View& view, double x, double y, double aspect) {
    // Half the picture's height, one unit in front of the camera.
    double half = std::tan(view.angle * radiansPerDegree / 2);

    // x and y run from 0 to 1 and down the picture, where the camera's axes run from the middle and
    // up. The angle is the height, so the aspect only widens.
    double right = (2 * x - 1) * half * aspect;
    double up = (1 - 2 * y) * half;

    return {view.position, unit(rotate(view.rotation, {right, up, -1}))};
}

} // namespace orrery
