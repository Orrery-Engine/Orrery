// What a drag of each grip does to the object's pose.
#include "editor/drag.h"

#include <algorithm>
#include <cmath>

namespace orrery::editor {

// The cosine or sine under which a ray counts as level with a line or a plane.
constexpr double level = 1e-12;

// The shortest a scale can make a column of the pose.
constexpr double smallest = 0.001;


// Puts this in one of the matrix's columns.
static void setColumn(Mat4& matrix, int index, Vec3 value) {
    double* cell = matrix.cell + index * 4;

    cell[0] = value.x;
    cell[1] = value.y;
    cell[2] = value.z;
}


// How far along the line through the origin its closest place to the ray is. Nothing when the ray
// runs level with the line, or when its own closest place is behind the eye.
static std::optional<double> onLine(const Ray& ray, Vec3 origin, Vec3 axis) {
    Vec3 between = ray.from - origin;
    double lean = dot(axis, ray.along);
    double open = 1 - lean * lean;
    if (!(open > level)) {
        return std::nullopt;
    }

    double onAxis = dot(axis, between);
    double onRay = dot(ray.along, between);
    double alongRay = (lean * onAxis - onRay) / open;
    if (!(alongRay > 0)) {
        return std::nullopt;
    }

    return (onAxis - lean * onRay) / open;
}


// Where the ray meets the plane through the origin, or nothing when it runs level with it or meets
// it behind the eye.
static std::optional<Vec3> onPlane(const Ray& ray, Vec3 origin, Vec3 normal) {
    double closing = dot(ray.along, normal);
    if (!(std::abs(closing) > level)) {
        return std::nullopt;
    }

    double ahead = dot(origin - ray.from, normal) / closing;
    if (!(ahead > 0)) {
        return std::nullopt;
    }

    return ray.from + ray.along * ahead;
}


// The amount, or the whole step nearest it when snapping.
static double stepped(double amount, double step, bool on) { return on ? std::round(amount / step) * step : amount; }


// The degrees a drag of a ring turns the object about its axis. radius is the ring's, in metres.
static std::optional<double> swept(const Ray& from, const Ray& to, Vec3 origin, Vec3 axis, double radius) {
    Vec3 toward = unit(origin - from.from);

    // A ring seen from its edge has a plane that passes through the eye, so meeting it gives
    // nonsense. It's rolled like a wheel instead. Only the start of the drag decides which.
    if (std::abs(dot(toward, axis)) < shallowSine) {
        auto first = onPlane(from, origin, toward);
        auto last = onPlane(to, origin, toward);
        if (!first || !last) {
            return std::nullopt;
        }

        // The way the side of the ring nearest the eye moves in a positive turn.
        Vec3 way = unit(cross(toward, axis));

        return dot(*last - *first, way) / radius / radiansPerDegree;
    }

    auto first = onPlane(from, origin, axis);
    auto last = onPlane(to, origin, axis);

    // A pointer on the very middle of the ring has no angle.
    if (!first || !last || *first == origin || *last == origin) {
        return std::nullopt;
    }

    Vec3 before = *first - origin;
    Vec3 after = *last - origin;

    return std::atan2(dot(axis, cross(before, after)), dot(before, after)) / radiansPerDegree;
}


// The share a column of this length is scaled by, snapped and then kept from going too small. A
// column already under the smallest can't shrink, and isn't lifted up to it either.
static double resized(double share, double size, const Snap& snap) {
    if (snap.on) {
        share = 1 + stepped(share - 1, snap.scale, true);
    }

    double least = size > smallest ? smallest / size : 1;

    return std::max(share, least);
}


// The share a drag of the middle square scales by: right or up grows, left or down shrinks, and the
// length of an arrow on screen doubles it.
static std::optional<double> pulled(const View& view, double height, const Ray& from, const Ray& to) {
    auto first = pixel(view, height, view.position + from.along);
    auto last = pixel(view, height, view.position + to.along);
    if (!first || !last) {
        return std::nullopt;
    }

    double right = last->x - first->x;
    double up = last->y - first->y;

    return 1 + (right + up) / gizmoPixels;
}


// The object's pose after a drag.
Mat4 dragged(const Mat4& start, const View& view, double height, Grip grip, const Ray& from, const Ray& to, const Snap& snap, bool own) {
    Vec3 origin = column(start, 3);
    auto arm = gizmoLength(view, height, origin);

    // Where there's no gizmo there's nothing to drag.
    if (!arm) {
        return start;
    }

    auto axes = directions(start, grip.kind, own);
    Vec3 axis = axes[grip.axis];
    Mat4 result = start;

    if (grip.kind == Grip::Kind::move) {
        auto first = onLine(from, origin, axis);
        auto last = onLine(to, origin, axis);
        if (!first || !last) {
            return start;
        }

        setColumn(result, 3, origin + axis * stepped(*last - *first, snap.move, snap.on));
    } else if (grip.kind == Grip::Kind::slide) {
        Vec3 across = axes[(grip.axis + 1) % 3];
        Vec3 along = axes[(grip.axis + 2) % 3];
        Vec3 square = cross(across, along);

        auto first = onPlane(from, origin, unit(square));
        auto last = onPlane(to, origin, unit(square));
        if (!first || !last) {
            return start;
        }

        // A skewed object's two axes aren't square to each other, so the move is split between
        // them rather than measured along each.
        Vec3 moved = *last - *first;
        double one = dot(cross(moved, along), square) / dot(square, square);
        double two = dot(cross(across, moved), square) / dot(square, square);

        Vec3 sideways = across * stepped(one, snap.move, snap.on);
        Vec3 onward = along * stepped(two, snap.move, snap.on);
        setColumn(result, 3, origin + sideways + onward);
    } else if (grip.kind == Grip::Kind::rotate) {
        auto degrees = swept(from, to, origin, axis, *arm);
        if (!degrees) {
            return start;
        }

        // Only the three axes turn, so the origin keeps every bit it had.
        Quat turn = about(axis, stepped(*degrees, snap.rotate, snap.on));
        for (int each = 0; each < 3; each++) {
            setColumn(result, each, rotate(turn, column(start, each)));
        }
    } else if (grip.kind == Grip::Kind::scale) {
        auto first = onLine(from, origin, axis);
        auto last = onLine(to, origin, axis);
        if (!first || !last) {
            return start;
        }

        Vec3 side = column(start, grip.axis);
        double share = *last / *first;

        // Looked at before the floor, which would take a NaN or an endless shrink for a small one.
        if (!std::isfinite(share)) {
            return start;
        }

        setColumn(result, grip.axis, side * resized(share, length(side), snap));
    } else if (grip.kind == Grip::Kind::scaleAll) {
        auto share = pulled(view, height, from, to);
        if (!share || !std::isfinite(*share)) {
            return start;
        }

        // The shortest column stops the drag, so the proportions hold. A column of 0 stays 0 and
        // doesn't count.
        double shortest = 0;
        for (int each = 0; each < 3; each++) {
            double size = length(column(start, each));
            if (size > 0 && (shortest == 0 || size < shortest)) {
                shortest = size;
            }
        }

        double times = resized(*share, shortest, snap);
        for (int each = 0; each < 3; each++) {
            setColumn(result, each, column(start, each) * times);
        }
    }

    // A number that isn't finite would reach a transform, and writing that throws.
    for (double each : result.cell) {
        if (!std::isfinite(each)) {
            return start;
        }
    }

    return result;
}

} // namespace orrery::editor
