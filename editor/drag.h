// Where a drag of the gizmo puts the object.
#pragma once

#include "core/maths.h"
#include "editor/gizmo.h"
#include "world/view.h"

namespace orrery::editor {

// The steps a drag lands on when snapping is on, counted from where it began.
struct Snap {
    double move = 0.25; // metres
    double rotate = 15; // degrees
    double scale = 0.1; // a share
    bool on = false;
};

// The object's pose in the world after the pointer has gone from one ray to the other. start, view,
// height and from are as they were when the grip was taken. Gives start back when there's no
// sensible answer.
Mat4 dragged(const Mat4& start, const View& view, double height, Grip grip, const Ray& from, const Ray& to, const Snap& snap, bool own);

} // namespace orrery::editor
