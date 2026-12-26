// The arithmetic of the editor's camera. Nothing here draws or reads a clock.
#include "editor/orbit.h"

#include <algorithm>
#include <cmath>

namespace orrery::editor {

// Degrees the camera goes round for each pixel dragged.
constexpr double degreesPerPixel = 0.25;

// Degrees of tilt either way. At 90 the camera is over the top, and a turn would spin the picture.
constexpr double steepest = 89;

// Metres from the centre that the camera never comes within.
constexpr double closest = 0.05;

// The share of the distance that's left after a notch of the wheel.
constexpr double notchShare = 0.9;

// The share of the view's height that a framed box's longest side fills, at the depth of its middle.
constexpr double filled = 0.6;

// Seconds in which easing gets to a tenth of the way it had left.
constexpr double settle = 0.3;

// How many times nearer than the centre the view still sees, and how many times farther.
constexpr double depthSpan = 10;

// The angle a pan is worked out at, in degrees, until slid is given the view's own.
constexpr double panAngle = View{}.angle;


// The camera's rotation at this orbit.
static Quat facing(const Orbit& orbit) { return rotation({orbit.tilt, orbit.turn, 0}); }


// The camera for this orbit.
View view(const Orbit& orbit, double angle) {
    View seen;
    seen.rotation = facing(orbit);
    seen.position = orbit.centre + rotate(seen.rotation, {0, 0, orbit.distance});
    seen.angle = angle;

    // Without this, a close look would cut away what's looked at, and so would a far one.
    seen.nearest = std::min(seen.nearest, orbit.distance / depthSpan);
    seen.farthest = std::max(seen.farthest, orbit.distance * depthSpan);

    return seen;
}


// The orbit after a drag.
Orbit turned(Orbit orbit, double x, double y) {
    orbit.turn -= x * degreesPerPixel;
    orbit.tilt -= y * degreesPerPixel;

    return limited(orbit);
}


// The orbit after a pan.
Orbit slid(Orbit orbit, double x, double y, double height) {
    // A minimised window has no height to divide by.
    if (!(height > 0)) {
        return orbit;
    }

    // What one pixel covers at the centre's depth.
    double metres = 2 * orbit.distance * std::tan(panAngle * radiansPerDegree / 2) / height;

    // The centre goes against the pointer, and y counts down where the camera's own up counts up.
    Vec3 across{-x * metres, y * metres, 0};
    orbit.centre = orbit.centre + rotate(facing(orbit), across);

    return orbit;
}


// The orbit after the wheel.
Orbit pushed(Orbit orbit, double notches) {
    orbit.distance *= std::pow(notchShare, notches);

    return limited(orbit);
}


// The orbit framing the box.
Orbit framed(Orbit orbit, const Box& box, double angle) {
    Vec3 size = box.most - box.least;
    double longest = std::max({size.x, size.y, size.z});

    orbit.centre = (box.least + box.most) / 2;
    orbit.distance = longest / 2 / (filled * std::tan(angle * radiansPerDegree / 2));

    return limited(orbit);
}


// The orbit on its way from one to another.
Orbit eased(const Orbit& from, const Orbit& to, double seconds) {
    // Taken as a power of the time, so that many short steps land where one long step does.
    double share = 1 - std::pow(0.1, seconds / settle);

    // The way round that's 180 degrees or less.
    double around = std::remainder(to.turn - from.turn, 360.0);

    return {
        from.centre + (to.centre - from.centre) * share,
        from.distance + (to.distance - from.distance) * share,
        from.turn + around * share,
        from.tilt + (to.tilt - from.tilt) * share,
    };
}


// The orbit held to what a person can reach.
Orbit limited(Orbit orbit) {
    orbit.distance = std::max(orbit.distance, closest);
    orbit.tilt = std::clamp(orbit.tilt, -steepest, steepest);

    return orbit;
}

} // namespace orrery::editor
