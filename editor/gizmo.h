// The handles on an object: which one the pointer is on, and where a drag of it puts the object.
#pragma once

#include "core/maths.h"
#include "world/overlay.h"
#include "world/view.h"

namespace orrery::editor {

// A part of the gizmo. axis is 0, 1 or 2 for X, Y or Z. A slide is across the plane that axis
// stands on, and scaleAll has no axis, so it's 0.
struct Grip {
    enum class Kind { none, move, slide, rotate, scale, scaleAll };

    Kind kind = Kind::none;
    int axis = 0;

    bool operator==(const Grip&) const = default;
};

// The steps a drag lands on when snapping is on, counted from where it began.
struct Snap {
    double move = 0.25; // metres
    double rotate = 15; // degrees
    double scale = 0.1; // a share
    bool on = false;
};

// The grip the ray is on, or one of kind none. The ray comes from the view's eye and height is the
// view's height in pixels. tool is none, move, rotate or scale. own picks the object's axes over
// the world's.
Grip over(
    const Mat4& pose,
    const View& view,
    double height,
    const Ray& ray,
    Grip::Kind tool,
    bool own
);

// The object's pose in the world after the pointer has gone from one ray to the other. start and
// from are as they were when the grip was taken. Gives start back when there's no sensible answer.
Mat4 dragged(
    const Mat4& start,
    Grip grip,
    const Ray& from,
    const Ray& to,
    const Snap& snap,
    bool own
);

// The strokes to draw for this tool, with the hot grip lit.
Overlay drawn(
    const Mat4& pose,
    const View& view,
    double height,
    Grip::Kind tool,
    Grip hot,
    bool own
);

} // namespace orrery::editor
