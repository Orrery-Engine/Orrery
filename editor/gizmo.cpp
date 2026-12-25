// The gizmo's shapes as strokes in the world, what the pointer is on, and what a drag does.
#include "editor/gizmo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

namespace orrery::editor {

// Sizes on screen, in pixels, from the object's origin. An arrow and a ring reach the same 90.
constexpr double gizmoReach = 90;
constexpr double arrowStart = 12; // clear of the middle, where the three would pile up
constexpr double headLength = 12;
constexpr double headWidth = 5;    // to each side
constexpr double squareStart = 25; // a slide square, along each of its two axes
constexpr double squareEnd = 45;
constexpr double armStart = 20; // clear of the scaleAll square
constexpr double crossReach = 5;
constexpr double middleReach = 8; // the scaleAll square, each way
constexpr int ringStrokes = 64;
constexpr double strokeWidth = 2;

// Pixels from a stroke within which the pointer is on its grip.
constexpr double grabReach = 6;

// Pixels under which two grips count as equally near, so that rounding doesn't decide between them.
constexpr double tie = 1e-9;

// The sine of about 11 degrees. An arrow or an arm closer than this to the line from the eye would
// move metres for a pixel, and so would a square or a ring seen this close to its edge.
constexpr double shallow = 0.2;

// The cosine or sine under which a ray counts as level with a line or a plane.
constexpr double level = 1e-12;

// The radius a ring is taken to have when it's rolled, and the length that doubles a scaleAll, as a
// share of the distance from the eye. dragged() isn't given the view. An eighth is what 90 pixels
// comes to in a view about 830 pixels high at 60 degrees.
constexpr double handShare = 1.0 / 8;

// The shortest a scale can make a column of the pose.
constexpr double smallest = 0.001;

// prototypes/editor/look.css, --axisX to --axisZLit.
constexpr Colour axisColours[3]{
    {245 / 255.f, 109 / 255.f, 103 / 255.f},
    {124 / 255.f, 203 / 255.f, 82 / 255.f},
    {103 / 255.f, 150 / 255.f, 248 / 255.f},
};
constexpr Colour litColours[3]{
    {255 / 255.f, 143 / 255.f, 137 / 255.f},
    {164 / 255.f, 236 / 255.f, 124 / 255.f},
    {134 / 255.f, 171 / 255.f, 255 / 255.f},
};
constexpr Colour middleColour{216 / 255.f, 216 / 255.f, 218 / 255.f};
constexpr Colour middleLit{1, 1, 1};


// The camera, ready to turn a point of the world into pixels from the middle of the view.
struct Screen {
    Vec3 eye, right, up, forward;
    double focal; // pixels that a metre square to the view covers at a depth of one metre
};

struct Pixel {
    double x = 0, y = 0;
};

struct Line {
    Vec3 from, to;
};

// One grip as it's shown. A square's strokes go round it in order.
struct Part {
    Grip grip;
    std::vector<Line> lines;
};


// The screen of a view this many pixels high.
static Screen screen(const View& view, double height) {
    double half = std::tan(view.angle * radiansPerDegree / 2);

    return {
        view.position,
        rotate(view.rotation, {1, 0, 0}),
        rotate(view.rotation, {0, 1, 0}),
        rotate(view.rotation, {0, 0, -1}),
        height / 2 / half,
    };
}


// Where the point shows, or nothing when it isn't in front of the eye.
static std::optional<Pixel> pixel(const Screen& camera, Vec3 point) {
    Vec3 way = point - camera.eye;
    double depth = dot(way, camera.forward);
    if (!(depth > 0)) {
        return std::nullopt;
    }

    double times = camera.focal / depth;

    return Pixel{dot(way, camera.right) * times, dot(way, camera.up) * times};
}


// One of the matrix's four columns: three axes and then the origin.
static Vec3 column(const Mat4& matrix, int index) {
    const double* cell = matrix.cell + index * 4;

    return {cell[0], cell[1], cell[2]};
}


// Puts this in one of the matrix's columns.
static void setColumn(Mat4& matrix, int index, Vec3 value) {
    double* cell = matrix.cell + index * 4;

    cell[0] = value.x;
    cell[1] = value.y;
    cell[2] = value.z;
}


// The three directions the grips of this kind stand along, each of length 1.
static std::array<Vec3, 3> directions(const Mat4& pose, Grip::Kind kind, bool own) {
    std::array<Vec3, 3> axes{Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}};

    // Scaling a turned object along the world's axes skews it, and under() drops skew, so the
    // object wouldn't end where the drag showed it. Scale therefore always takes the object's own.
    if (!own && kind != Grip::Kind::scale && kind != Grip::Kind::scaleAll) {
        return axes;
    }

    for (int axis = 0; axis < 3; axis++) {
        // A column of zeros has no direction, and the world's axis stands in for it.
        if (column(pose, axis) != Vec3{}) {
            axes[axis] = unit(column(pose, axis));
        }
    }

    return axes;
}


// Two directions of length 1, square to the axis and to each other. A turn from the first to the
// second goes the positive way round the axis.
static std::array<Vec3, 2> sides(Vec3 axis) {
    Vec3 other = std::abs(axis.x) < 0.9 ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    Vec3 first = unit(cross(axis, other));

    return {first, cross(axis, first)};
}


// The strokes of one grip, round this origin. metre is how many metres a pixel is there.
static std::vector<Line> shape(
    Grip grip,
    Vec3 origin,
    const std::array<Vec3, 3>& axes,
    const Screen& camera,
    double metre
) {
    Vec3 axis = axes[grip.axis];
    auto [first, second] = sides(axis);

    auto at = [&](Vec3 way, double pixels) { return origin + way * (pixels * metre); };
    std::vector<Line> lines;

    if (grip.kind == Grip::Kind::move) {
        Vec3 tip = at(axis, gizmoReach);
        Vec3 neck = at(axis, gizmoReach - headLength);
        lines.push_back({at(axis, arrowStart), tip});

        for (Vec3 side : {first, second, first * -1, second * -1}) {
            lines.push_back({tip, neck + side * (headWidth * metre)});
        }
    } else if (grip.kind == Grip::Kind::rotate) {
        auto point = [&](int step) {
            double angle = 2 * std::numbers::pi * step / ringStrokes;

            return at(first * std::cos(angle) + second * std::sin(angle), gizmoReach);
        };

        for (int step = 0; step < ringStrokes; step++) {
            lines.push_back({point(step), point(step + 1)});
        }
    } else if (grip.kind == Grip::Kind::scale) {
        Vec3 tip = at(axis, gizmoReach);
        lines.push_back({at(axis, armStart), tip});

        for (Vec3 side : {first, second}) {
            Vec3 half = side * (crossReach * metre);
            lines.push_back({tip - half, tip + half});
        }
    } else {
        // The two squares, each as its four corners in order.
        std::array<Vec3, 4> corners;

        if (grip.kind == Grip::Kind::slide) {
            Vec3 across = axes[(grip.axis + 1) % 3];
            Vec3 along = axes[(grip.axis + 2) % 3];
            auto corner = [&](double one, double two) {
                return origin + across * (one * metre) + along * (two * metre);
            };

            corners = {
                corner(squareStart, squareStart),
                corner(squareEnd, squareStart),
                corner(squareEnd, squareEnd),
                corner(squareStart, squareEnd),
            };
        } else {
            Vec3 right = camera.right * (middleReach * metre);
            Vec3 up = camera.up * (middleReach * metre);
            corners = {
                origin - right - up,
                origin + right - up,
                origin + right + up,
                origin - right + up,
            };
        }

        for (int each = 0; each < 4; each++) {
            lines.push_back({corners[each], corners[(each + 1) % 4]});
        }
    }

    return lines;
}


// Whether the grip is seen well enough to be dragged. toward is the way from the eye to the origin.
static bool usable(Grip grip, const std::array<Vec3, 3>& axes, Vec3 toward) {
    if (grip.kind == Grip::Kind::move || grip.kind == Grip::Kind::scale) {
        return length(cross(axes[grip.axis], toward)) >= shallow;
    }

    if (grip.kind == Grip::Kind::slide) {
        Vec3 square = unit(cross(axes[(grip.axis + 1) % 3], axes[(grip.axis + 2) % 3]));

        return std::abs(dot(square, toward)) >= shallow;
    }

    // A ring seen edge on is rolled instead, and the middle square always faces the eye.
    return true;
}


// The grips on show, in the order that settles a tie.
static std::vector<Part> gizmo(
    const Mat4& pose,
    const View& view,
    double height,
    Grip::Kind tool,
    bool own
) {
    Screen camera = screen(view, height);
    Vec3 origin = column(pose, 3);
    double depth = dot(origin - camera.eye, camera.forward);

    // Asked this way round so that a NaN leaves no gizmo either.
    if (!(height > 0) || !(depth > view.nearest)) {
        return {};
    }

    std::vector<Grip> wanted;
    auto three = [&](Grip::Kind kind) {
        for (int axis = 0; axis < 3; axis++) {
            wanted.push_back({kind, axis});
        }
    };

    if (tool == Grip::Kind::move) {
        three(Grip::Kind::move);
        three(Grip::Kind::slide);
    } else if (tool == Grip::Kind::rotate) {
        three(Grip::Kind::rotate);
    } else if (tool == Grip::Kind::scale) {
        three(Grip::Kind::scale);
        wanted.push_back({Grip::Kind::scaleAll, 0});
    }

    Vec3 toward = unit(origin - camera.eye);
    std::vector<Part> parts;

    for (Grip grip : wanted) {
        auto axes = directions(pose, grip.kind, own);
        if (!usable(grip, axes, toward)) {
            continue;
        }

        Part part{grip, shape(grip, origin, axes, camera, depth / camera.focal)};

        // A grip with any point beside or behind the eye has no true picture.
        bool ahead = true;
        for (const Line& line : part.lines) {
            ahead = ahead && pixel(camera, line.from) && pixel(camera, line.to);
        }

        if (ahead) {
            parts.push_back(std::move(part));
        }
    }

    return parts;
}


// How many pixels the point is from the stretch between two others.
static double apart(Pixel point, Pixel from, Pixel to) {
    double x = to.x - from.x;
    double y = to.y - from.y;
    double whole = x * x + y * y;

    double share = 0;
    if (whole > 0) {
        share = std::clamp(((point.x - from.x) * x + (point.y - from.y) * y) / whole, 0.0, 1.0);
    }

    return std::hypot(from.x + x * share - point.x, from.y + y * share - point.y);
}


// How many pixels the pointer is from the grip, which is 0 anywhere inside a square.
static double distance(const Screen& camera, const Part& part, Pixel pointer) {
    double nearest = std::numeric_limits<double>::infinity();
    int left = 0;
    int right = 0;

    for (const Line& line : part.lines) {
        // gizmo() has already left out any grip with a point that has no pixel.
        Pixel from = *pixel(camera, line.from);
        Pixel to = *pixel(camera, line.to);
        nearest = std::min(nearest, apart(pointer, from, to));

        double turn =
            (to.x - from.x) * (pointer.y - from.y) - (to.y - from.y) * (pointer.x - from.x);
        left += turn > 0 ? 1 : 0;
        right += turn < 0 ? 1 : 0;
    }

    // Inside a square the pointer is on the same side of all four edges.
    bool square = part.grip.kind == Grip::Kind::slide || part.grip.kind == Grip::Kind::scaleAll;
    if (square && (left == 4 || right == 4)) {
        return 0;
    }

    return nearest;
}


// The grip the ray is on.
Grip over(
    const Mat4& pose,
    const View& view,
    double height,
    const Ray& ray,
    Grip::Kind tool,
    bool own
) {
    Screen camera = screen(view, height);
    auto pointer = pixel(camera, camera.eye + ray.along);
    if (!pointer) {
        return {};
    }

    Grip found;
    double nearest = grabReach;

    for (const Part& part : gizmo(pose, view, height, tool, own)) {
        double away = distance(camera, part, *pointer);
        bool nearer = found.kind == Grip::Kind::none ? away <= grabReach : away < nearest - tie;

        if (nearer) {
            found = part.grip;
            nearest = away;
        }
    }

    return found;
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
static double stepped(double amount, double step, bool on) {
    return on ? std::round(amount / step) * step : amount;
}


// The degrees a drag of a ring turns the object about its axis.
static std::optional<double> swept(const Ray& from, const Ray& to, Vec3 origin, Vec3 axis) {
    Vec3 toward = unit(origin - from.from);

    // A ring seen from its edge has a plane that passes through the eye, so meeting it gives
    // nonsense. It's rolled like a wheel instead. Only the start of the drag decides which.
    if (std::abs(dot(toward, axis)) < shallow) {
        auto first = onPlane(from, origin, toward);
        auto last = onPlane(to, origin, toward);
        if (!first || !last) {
            return std::nullopt;
        }

        // The way the side of the ring nearest the eye moves in a positive turn.
        Vec3 way = unit(cross(toward, axis));
        double radius = length(origin - from.from) * handShare;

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


// The share a drag of the middle square scales by: right or up grows, left or down shrinks.
static std::optional<double> pulled(const Ray& from, const Ray& to, Vec3 origin) {
    Vec3 toward = unit(origin - from.from);
    auto first = onPlane(from, origin, toward);
    auto last = onPlane(to, origin, toward);
    if (!first || !last) {
        return std::nullopt;
    }

    // The editor's camera never rolls, so right is level. Straight up or down there's no telling
    // from these, and the world's X is taken.
    Vec3 right = cross(toward, {0, 1, 0});
    right = length(right) > level ? unit(right) : Vec3{1, 0, 0};
    Vec3 up = cross(right, toward);

    Vec3 moved = *last - *first;
    double pull = dot(moved, right) + dot(moved, up);

    return 1 + pull / (length(origin - from.from) * handShare);
}


// The object's pose after a drag.
Mat4 dragged(
    const Mat4& start,
    Grip grip,
    const Ray& from,
    const Ray& to,
    const Snap& snap,
    bool own
) {
    Vec3 origin = column(start, 3);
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
        auto degrees = swept(from, to, origin, axis);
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
        auto share = pulled(from, to, origin);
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


// The strokes to draw.
Overlay drawn(
    const Mat4& pose,
    const View& view,
    double height,
    Grip::Kind tool,
    Grip hot,
    bool own
) {
    Overlay overlay;

    for (const Part& part : gizmo(pose, view, height, tool, own)) {
        bool lit = part.grip == hot;

        Colour colour = (lit ? litColours : axisColours)[part.grip.axis];
        if (part.grip.kind == Grip::Kind::scaleAll) {
            colour = lit ? middleLit : middleColour;
        }

        for (const Line& line : part.lines) {
            overlay.strokes.push_back({line.from, line.to, colour, strokeWidth});
        }
    }

    return overlay;
}

} // namespace orrery::editor
