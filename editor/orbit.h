// The editor's camera, which goes round a point of the level: turning, panning, zooming, framing
// and easing.
#pragma once

#include "core/maths.h"
#include "world/view.h"

namespace orrery::editor {

// Where the camera is. It looks at centre from distance metres off. turn is about the world's Y and
// tilt about the camera's own X, turn first, both in degrees. At turn 0 and tilt 0 it stands along
// +Z from the centre, and a negative tilt looks down from above. turn is never wrapped, so it can
// read 370 or -90.
struct Orbit {
    Vec3 centre;
    double distance = 5, turn = 0, tilt = -20;
};

// The camera for this orbit. angle is the height of the view in degrees. nearest and farthest move
// out from a View's own when the distance needs them to.
View view(const Orbit& orbit, double angle);

// The orbit after the pointer has been dragged x pixels right and y pixels down. The level follows
// the hand, so a drag right takes the camera left and a drag down lifts it.
Orbit turned(Orbit orbit, double x, double y);

// The orbit after a pan of x pixels right and y pixels down, in a view height pixels high. A point
// as deep as the centre stays under the pointer. This holds only at a View's starting angle, 60
// degrees, as there's no angle to pass in. A height of 0 or less changes nothing.
Orbit slid(Orbit orbit, double x, double y, double height);

// The orbit after this many notches of the wheel. Positive notches go in.
Orbit pushed(Orbit orbit, double notches);

// The orbit looking at the box's middle, far enough off that its longest side fills 0.6 of the
// height of a view with this angle, in degrees. turn and tilt stay.
Orbit framed(Orbit orbit, const Box& box, double angle);

// Where a view at from, heading for to, has got to after this many seconds. It goes the short way
// round, so from 350 to 10 the turn passes through 370 and ends there.
Orbit eased(const Orbit& from, const Orbit& to, double seconds);

// The orbit held to what a person can reach: tilt from -89 to 89, and distance 5 cm or more.
Orbit limited(Orbit orbit);

} // namespace orrery::editor
