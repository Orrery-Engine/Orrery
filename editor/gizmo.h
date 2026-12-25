// The handles on an object: which one the pointer is on, and the strokes that show them.
#pragma once

#include "core/maths.h"
#include "world/overlay.h"
#include "world/view.h"

#include <array>
#include <optional>

namespace orrery::editor {

// Pixels on screen from the object's origin to the end of an arrow and to a ring.
inline constexpr double gizmoPixels = 90;

// The sine of about 11 degrees. An arrow or an arm closer than this to the line from the eye would
// move metres for a pixel, and so would a square or a ring seen this close to its edge.
inline constexpr double shallowSine = 0.2;

// A part of the gizmo. axis is 0, 1 or 2 for X, Y or Z. A slide is across the plane that axis
// stands on, and scaleAll has no axis, so it's 0.
struct Grip {
    enum class Kind { none, move, slide, rotate, scale, scaleAll };

    Kind kind = Kind::none;
    int axis = 0;

    bool operator==(const Grip&) const = default;
};

// A place on the screen, in pixels right and up from the middle of the view.
struct Pixel {
    double x = 0, y = 0;
};

// The grip the ray is on, or one of kind none. The ray comes from the view's eye and height is the
// view's height in pixels. tool is none, move, rotate or scale. own picks the object's axes over
// the world's.
Grip over(const Mat4& pose, const View& view, double height, const Ray& ray, Grip::Kind tool, bool own);

// The strokes to draw for this tool, with the hot grip lit.
Overlay drawn(const Mat4& pose, const View& view, double height, Grip::Kind tool, Grip hot, bool own);

// The rest is what a drag needs too.

// One of the matrix's four columns: three axes and then the origin.
Vec3 column(const Mat4& matrix, int index);

// The three directions the grips of this kind stand along, each of length 1.
std::array<Vec3, 3> directions(const Mat4& pose, Grip::Kind kind, bool own);

// Where the point shows, or nothing when it isn't in front of the eye.
std::optional<Pixel> pixel(const View& view, double height, Vec3 point);

// The metres that gizmoPixels come to at this origin, or nothing where there's no gizmo.
std::optional<double> gizmoLength(const View& view, double height, Vec3 origin);

} // namespace orrery::editor
