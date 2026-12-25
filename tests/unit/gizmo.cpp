// The gizmo's numbers, each worked out by hand beside its test.
#include "editor/gizmo.h"

#include "core/random.h"
#include "describe/builtin.h"
#include "world/pose.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

using namespace orrery;
using namespace orrery::editor;

namespace {

// The view every test uses is 600 pixels high at 60 degrees. A metre square to it at a depth of
// one metre is then 300 / tan 30 = 519.6152 pixels, and a pixel at a depth of d metres is
// d * tan 30 / 300 metres.
constexpr double height = 600;
const double tan30 = std::tan(std::numbers::pi / 6);
const double focal = 300 / tan30;

constexpr Grip::Kind none = Grip::Kind::none;
constexpr Grip::Kind move = Grip::Kind::move;
constexpr Grip::Kind slide = Grip::Kind::slide;
constexpr Grip::Kind rotating = Grip::Kind::rotate;
constexpr Grip::Kind scaling = Grip::Kind::scale;
constexpr Grip::Kind scaleAll = Grip::Kind::scaleAll;


// A view that stands this far back from a point, turned about Y and then tilted about X. A
// negative tilt looks down.
View looking(Vec3 at, double distance, double turn = 0, double tilt = 0) {
    Quat rotation = about({0, 1, 0}, turn) * about({1, 0, 0}, tilt);

    return {at + rotate(rotation, {0, 0, distance}), rotation};
}


// The ray from the eye through a point of the world.
Ray at(const View& view, Vec3 point) { return {view.position, unit(point - view.position)}; }


// The ray from the eye through a pixel, counted right and up from the middle of the view.
Ray pixelRay(const View& view, double x, double y) {
    return {view.position, unit(rotate(view.rotation, {x / focal, y / focal, -1}))};
}


// Where a point shows, in pixels from the middle. It undoes the camera's turn with the opposite
// turn, which isn't how the gizmo does it.
Vec3 seen(const View& view, Vec3 point) {
    Quat back{-view.rotation.x, -view.rotation.y, -view.rotation.z, view.rotation.w};
    Vec3 local = rotate(back, point - view.position);

    return {local.x / -local.z * focal, local.y / -local.z * focal, 0};
}


Mat4 placed(Vec3 origin) {
    Mat4 pose;
    pose.cell[12] = origin.x;
    pose.cell[13] = origin.y;
    pose.cell[14] = origin.z;

    return pose;
}


// A pose with these three columns, at this origin.
Mat4 columns(Vec3 first, Vec3 second, Vec3 third, Vec3 origin = {}) {
    return {{
        first.x, first.y, first.z, 0,    // X
        second.x, second.y, second.z, 0, // Y
        third.x, third.y, third.z, 0,    // Z
        origin.x, origin.y, origin.z, 1  // where the origin goes
    }};
}


Vec3 column(const Mat4& pose, int index) {
    const double* cell = pose.cell + index * 4;

    return {cell[0], cell[1], cell[2]};
}


void check(Vec3 found, Vec3 wanted) {
    CHECK(std::abs(found.x - wanted.x) < 1e-9);
    CHECK(std::abs(found.y - wanted.y) < 1e-9);
    CHECK(std::abs(found.z - wanted.z) < 1e-9);
}


bool same(Colour one, Colour two) {
    return one.red == two.red && one.green == two.green && one.blue == two.blue;
}


// look.css: #f56d67 and #7ccb52 and #6796f8, lit #ff8f89, #a4ec7c, #86abff. The middle square is
// #d8d8da and lit white.
const Colour plain[3]{
    {245 / 255.f, 109 / 255.f, 103 / 255.f},
    {124 / 255.f, 203 / 255.f, 82 / 255.f},
    {103 / 255.f, 150 / 255.f, 248 / 255.f},
};
const Colour lit[3]{
    {1, 143 / 255.f, 137 / 255.f},
    {164 / 255.f, 236 / 255.f, 124 / 255.f},
    {134 / 255.f, 171 / 255.f, 1},
};
const Colour middle{216 / 255.f, 216 / 255.f, 218 / 255.f};


bool isLit(Colour colour) {
    return same(colour, lit[0]) || same(colour, lit[1]) || same(colour, lit[2]) ||
           same(colour, {1, 1, 1});
}


// The strokes that light up when this grip is hot, which are the grip's own.
std::vector<Overlay::Stroke> strokesOf(
    const Mat4& pose,
    const View& view,
    Grip grip,
    Grip::Kind tool,
    bool own = false
) {
    std::vector<Overlay::Stroke> found;

    for (const auto& stroke : drawn(pose, view, height, tool, grip, own).strokes) {
        if (isLit(stroke.colour)) {
            found.push_back(stroke);
        }
    }

    return found;
}


// How many pixels a point of the screen is from a stroke.
double apart(const View& view, Vec3 pointer, const Overlay::Stroke& stroke) {
    Vec3 from = seen(view, stroke.from);
    Vec3 way = seen(view, stroke.to) - from;
    double share = std::clamp(dot(pointer - from, way) / dot(way, way), 0.0, 1.0);

    return length(from + way * share - pointer);
}


// Which comes first when two grips are as near.
int rank(Grip grip) { return int(grip.kind) * 3 + grip.axis; }


// A world with the built in components.
struct Level {
    Random random{34};
    Schema schema;
    World world{schema};

    Level() { builtin(schema); }

    Id place(Vec3 position, Quat turn, double scale, Id parent = {}) {
        Id id = Id::make(Id::Kind::object, random);
        REQUIRE(world.create(id, "Object", parent).ok());
        REQUIRE(world.add(id, "transform").ok());
        set(id, {{position.x, position.y, position.z},
                 {turn.x, turn.y, turn.z, turn.w},
                 {scale, scale, scale}});

        return id;
    }

    void set(Id id, const Transform& transform) { *world.edit<Transform>(id) = transform; }
};

} // namespace


TEST_CASE("an arrow reaches 90 pixels on screen at 2 m and at 200 m") {
    for (double depth : {2.0, 200.0}) {
        // Off to one side, so the distance from the eye is 1.082 times the depth and can't pass
        // for it. X and Y are square to the view.
        Vec3 origin{0.4 * depth, 0.1 * depth, 0};
        View view = looking({}, depth);

        for (int axis : {0, 1}) {
            double longest = 0;
            for (const auto& stroke : strokesOf(placed(origin), view, {move, axis}, move)) {
                Vec3 tip = seen(view, stroke.to) - seen(view, origin);
                longest = std::max(longest, length(tip));
            }

            CHECK(std::abs(longest - 90) < 1e-9);
        }
    }
}


TEST_CASE("the pointer on the X arrow is over move 0") {
    View view = looking({}, 2);

    CHECK(over(Mat4{}, view, height, pixelRay(view, 60, 0), move, false) == Grip{move, 0});
    CHECK(over(Mat4{}, view, height, pixelRay(view, 0, 60), move, false) == Grip{move, 1});
}


TEST_CASE("a pointer 5.9 pixels from a grip is on it and 6.1 isn't") {
    View view = looking({}, 2);

    // Below the X arrow, away from the Z square, which lies above it from 25 to 45.
    CHECK(over(Mat4{}, view, height, pixelRay(view, 50, -5.9), move, false) == Grip{move, 0});
    CHECK(over(Mat4{}, view, height, pixelRay(view, 50, -6.1), move, false) == Grip{});
}


TEST_CASE("the pointer 7 pixels off every grip is over none") {
    View view = looking({}, 2);

    CHECK(over(Mat4{}, view, height, pixelRay(view, 60, -7), move, false) == Grip{});
    CHECK(over(Mat4{}, view, height, pixelRay(view, -30, -30), move, false) == Grip{});
}


TEST_CASE("the middle of every stroke drawn is over its grip or one as near") {
    Vec3 origin{1, 2, 3};
    View view = looking(origin, 4, 35, -25);
    Mat4 pose = columns({0.8, 0, -0.6}, {0, 1, 0}, {0.6, 0, 0.8}, origin);

    const std::pair<Grip::Kind, std::vector<Grip::Kind>> tools[]{
        {move, {move, slide}},
        {rotating, {rotating}},
        {scaling, {scaling, scaleAll}},
    };

    for (const auto& [tool, kinds] : tools) {
        size_t counted = 0;

        for (Grip::Kind kind : kinds) {
            for (int axis = 0; axis < (kind == scaleAll ? 1 : 3); axis++) {
                Grip grip{kind, axis};

                for (const auto& stroke : strokesOf(pose, view, grip, tool, true)) {
                    counted++;
                    Vec3 half = (seen(view, stroke.from) + seen(view, stroke.to)) * 0.5;
                    Ray ray = pixelRay(view, half.x, half.y);
                    Grip found = over(pose, view, height, ray, tool, true);

                    CHECK(found.kind != none);
                    if (found == grip) {
                        continue;
                    }

                    // Something else may only win by coming first and being just as near.
                    CHECK(rank(found) < rank(grip));

                    double nearest = std::numeric_limits<double>::infinity();
                    for (const auto& other : strokesOf(pose, view, found, tool, true)) {
                        nearest = std::min(nearest, apart(view, half, other));
                    }

                    CHECK((nearest < 1e-6 || found.kind == slide || found.kind == scaleAll));
                }
            }
        }

        // Every stroke belonged to one of the grips asked about.
        CHECK(counted == drawn(pose, view, height, tool, {}, true).strokes.size());
        CHECK(counted > 0);
    }
}


TEST_CASE("each square's inside is a slide with its own axis") {
    // Looking from (1, 1, 1), so no square is edge on. 3 m from the origin, 35 pixels is the
    // middle of a square along each side, 10 pixels from its edges.
    View view = looking({}, 3, 45, -35.264);
    double metre = 3 * tan30 / 300;

    const Vec3 centres[]{{0, 35, 35}, {35, 0, 35}, {35, 35, 0}};

    for (int axis = 0; axis < 3; axis++) {
        Ray ray = at(view, centres[axis] * metre);
        CHECK(over(Mat4{}, view, height, ray, move, false) == Grip{slide, axis});
    }
}


TEST_CASE("a turned object's arrows follow it only with own") {
    // A quarter turn about Y takes the object's X to the world's -Z and its Z to the world's X.
    Mat4 pose = columns({0, 0, -1}, {0, 1, 0}, {1, 0, 0});
    View view = looking({}, 3, 30, -45);
    double metre = 3 * tan30 / 300;

    Ray alongX = at(view, {60 * metre, 0, 0});
    Ray alongBack = at(view, {0, 0, -60 * metre});

    CHECK(over(pose, view, height, alongBack, move, true) == Grip{move, 0});
    CHECK(over(pose, view, height, alongX, move, true) == Grip{move, 2});

    CHECK(over(pose, view, height, alongX, move, false) == Grip{move, 0});
    CHECK(over(pose, view, height, alongBack, move, false) == Grip{});
}


TEST_CASE("the scale tool takes the object's axes whether own is asked or not") {
    Mat4 pose = columns({0, 0, -1}, {0, 1, 0}, {1, 0, 0});
    View view = looking({}, 3, 30, -45);
    double metre = 3 * tan30 / 300;

    Ray from = at(view, {0, 0, -60 * metre});
    Ray to = at(view, {0, 0, -120 * metre});

    CHECK(over(pose, view, height, from, scaling, false) == Grip{scaling, 0});
    CHECK(over(pose, view, height, from, scaling, true) == Grip{scaling, 0});
    CHECK(
        dragged(pose, {scaling, 0}, from, to, {}, false) ==
        dragged(pose, {scaling, 0}, from, to, {}, true)
    );

    auto one = drawn(pose, view, height, scaling, {}, false).strokes;
    auto two = drawn(pose, view, height, scaling, {}, true).strokes;
    REQUIRE(one.size() == two.size());

    for (size_t index = 0; index < one.size(); index++) {
        CHECK(one[index].from == two[index].from);
        CHECK(one[index].to == two[index].to);
    }
}


TEST_CASE("an object with no gizmo has nothing drawn and nothing to be over") {
    View view = looking({}, 2);
    Ray ahead = pixelRay(view, 0, 0);

    // Behind the eye, nearer than the 0.1 m the view starts at, and a view with no height.
    for (double z : {5.0, 1.95}) {
        Mat4 pose = placed({0, 0, z});

        CHECK(drawn(pose, view, height, move, {}, false).strokes.empty());
        CHECK(over(pose, view, height, ahead, move, false) == Grip{});
    }

    CHECK(drawn(Mat4{}, view, 0, move, {}, false).strokes.empty());
    CHECK(over(Mat4{}, view, 0, pixelRay(view, 0, 0), move, false) == Grip{});
}


TEST_CASE("a tool that isn't move, rotate or scale shows nothing") {
    View view = looking({}, 2);

    for (Grip::Kind tool : {none, slide, scaleAll}) {
        CHECK(drawn(Mat4{}, view, height, tool, {}, false).strokes.empty());
        CHECK(over(Mat4{}, view, height, pixelRay(view, 60, 0), tool, false) == Grip{});
    }
}


TEST_CASE("an arrow near the line from the eye and a square near edge on are left out") {
    // The eye is in the XZ plane, so the sine between X and the line to the origin is the sine of
    // the turn away from X. The same number is how far the Z square is from edge on.
    for (auto [sine, shown] : {std::pair{0.19, false}, std::pair{0.21, true}}) {
        View view = looking({}, 3, 90 - std::asin(sine) / radiansPerDegree);

        CHECK(strokesOf(Mat4{}, view, {move, 0}, move).empty() != shown);
        CHECK(strokesOf(Mat4{}, view, {slide, 2}, move).empty() != shown);
        CHECK(strokesOf(Mat4{}, view, {scaling, 0}, scaling).empty() != shown);

        // Y's square lies in the plane the eye is in, and the rings stay however they're seen.
        CHECK(strokesOf(Mat4{}, view, {slide, 1}, move).empty());
        CHECK(strokesOf(Mat4{}, view, {rotating, 1}, rotating).size() == 64);
    }
}


TEST_CASE("an arrow is judged against the line to the object, not the way the camera looks") {
    // Z runs the way the camera looks, but the line from the eye to (1, 0, 0) is at a sine of
    // 1 / sqrt 5 = 0.45 to it.
    View view = looking({}, 2);

    CHECK(strokesOf(placed({1, 0, 0}), view, {move, 2}, move).size() == 5);
    CHECK(strokesOf(Mat4{}, view, {move, 2}, move).empty());
}


TEST_CASE("a ring has a radius of 90 pixels and lies square to its axis") {
    View view = looking({}, 3, 30, -40);
    double radius = 90 * 3 * tan30 / 300;

    for (int axis = 0; axis < 3; axis++) {
        auto ring = strokesOf(Mat4{}, view, {rotating, axis}, rotating);
        REQUIRE(ring.size() == 64);

        for (const auto& stroke : ring) {
            double part[]{stroke.from.x, stroke.from.y, stroke.from.z};

            CHECK(std::abs(part[axis]) < 1e-9);
            CHECK(std::abs(length(stroke.from) - radius) < 1e-9);
        }
    }
}


TEST_CASE("only the hot grip is lit, in strokes of 2 pixels that show through") {
    View view = looking({}, 3, 45, -35.264);

    Overlay hot = drawn(Mat4{}, view, height, move, {move, 0}, false);
    int bright = 0;

    for (const auto& stroke : hot.strokes) {
        CHECK(stroke.width == 2);
        CHECK(stroke.through);

        if (isLit(stroke.colour)) {
            CHECK(same(stroke.colour, lit[0]));
            bright++;
        } else {
            bool usual = same(stroke.colour, plain[0]) || same(stroke.colour, plain[1]) ||
                         same(stroke.colour, plain[2]);
            CHECK(usual);
        }
    }

    // The arrow's shaft and four strokes of its head. The X square shares the axis and stays dim.
    CHECK(bright == 5);
    CHECK(hot.strokes.size() == 3 * 5 + 3 * 4);

    for (const auto& stroke : drawn(Mat4{}, view, height, move, {}, false).strokes) {
        CHECK_FALSE(isLit(stroke.colour));
    }

    REQUIRE(strokesOf(Mat4{}, view, {slide, 1}, move).size() == 4);
    CHECK(same(strokesOf(Mat4{}, view, {slide, 1}, move)[0].colour, lit[1]));

    REQUIRE(strokesOf(Mat4{}, view, {scaleAll, 0}, scaling).size() == 4);
    CHECK(same(strokesOf(Mat4{}, view, {scaleAll, 0}, scaling)[0].colour, {1, 1, 1}));
    REQUIRE_FALSE(drawn(Mat4{}, view, height, scaling, {}, false).strokes.empty());
    CHECK(same(drawn(Mat4{}, view, height, scaling, {}, false).strokes.back().colour, middle));
}


TEST_CASE("dragging the X arrow one metre moves the pose one metre along X") {
    // Grabbed 0.2 m along the arrow and let go at 1.2 m, so it mustn't jump to the pointer.
    View view = looking({}, 2);
    Ray from = at(view, {0.2, 0, 0});
    Ray to = at(view, {1.2, 0, 0});

    Mat4 moved = dragged(Mat4{}, {move, 0}, from, to, {}, false);

    check(column(moved, 3), {1, 0, 0});
    check(column(moved, 0), {1, 0, 0});
}


TEST_CASE("with snapping a drag of 0.6 m moves half a metre") {
    // 0.6 is 2.4 steps of 0.25, which rounds to 2.
    View view = looking({}, 2);
    Ray from = at(view, {0.2, 0, 0});
    Ray to = at(view, {0.8, 0, 0});

    Mat4 moved = dragged(Mat4{}, {move, 0}, from, to, {.on = true}, false);

    check(column(moved, 3), {0.5, 0, 0});
}


TEST_CASE("a turned object dragged along its own X goes where its X points") {
    // Turned 30 degrees about Y, X is (cos 30, 0, -sin 30).
    Vec3 x{std::sqrt(3.0) / 2, 0, -0.5};
    Mat4 pose = columns(x, {0, 1, 0}, {0.5, 0, std::sqrt(3.0) / 2});
    View view = looking({}, 3, 0, -30);

    Mat4 moved = dragged(pose, {move, 0}, at(view, x * 0.2), at(view, x * 1.2), {}, true);

    check(column(moved, 3), x);
}


TEST_CASE("a child of a turned parent ends where the drag put it") {
    Level level;
    Quat turn = about({0, 1, 0}, 25) * about({1, 0, 0}, 10);
    Id parent = level.place({1, 2, 3}, turn, 2);
    Id child = level.place({1, 0, 0}, about({0, 0, 1}, 15), 1, parent);

    Mat4 start = pose(level.world, child);
    Vec3 origin = column(start, 3);
    Vec3 x = unit(column(start, 0));
    View view = looking(origin, 4, 0, -30);

    Mat4 wanted =
        dragged(start, {move, 0}, at(view, origin + x * 0.1), at(view, origin + x), {}, true);
    check(column(wanted, 3), origin + x * 0.9);

    level.set(child, under(level.world, parent, wanted));
    Mat4 ended = pose(level.world, child);

    for (int cell = 0; cell < 16; cell++) {
        CHECK(std::abs(ended.cell[cell] - wanted.cell[cell]) < 1e-9);
    }
}


TEST_CASE("a slide on a tilted view moves across the plane, each way snapping by itself") {
    // From (0.5, 0, 0.5) to (1.12, 0, 0.1) is 0.62 in X, which snaps to 0.5, and -0.4 in Z, which
    // snaps to -0.5.
    View view = looking({}, 4, 20, -50);
    Ray from = at(view, {0.5, 0, 0.5});
    Ray to = at(view, {1.12, 0, 0.1});

    check(column(dragged(Mat4{}, {slide, 1}, from, to, {}, false), 3), {0.62, 0, -0.4});
    check(column(dragged(Mat4{}, {slide, 1}, from, to, {.on = true}, false), 3), {0.5, 0, -0.5});
}


TEST_CASE("a skewed object's slide snaps along each of its own two axes") {
    // Z leans 45 degrees toward X. A move of 0.62 along it and 0.38 along X snaps to 0.5 of each.
    Vec3 lean = unit(Vec3{1, 0, 1});
    Mat4 pose = columns({1, 0, 0}, {0, 1, 0}, {1, 0, 1});
    View view = looking({}, 4, 0, -50);

    Vec3 start{0.3, 0, 0.3};
    Vec3 end = start + lean * 0.62 + Vec3{0.38, 0, 0};
    Mat4 moved = dragged(pose, {slide, 1}, at(view, start), at(view, end), {.on = true}, true);

    check(column(moved, 3), lean * 0.5 + Vec3{0.5, 0, 0});
}


TEST_CASE("a quarter turn round Y takes X to -Z and counts as plus 90") {
    View view = looking({}, 4, 0, -45);

    Mat4 turned =
        dragged(Mat4{}, {rotating, 1}, at(view, {1, 0, 0}), at(view, {0, 0, -1}), {}, false);

    check(column(turned, 0), {0, 0, -1});
    check(column(turned, 2), {1, 0, 0});
}


TEST_CASE("a rotation of 37 degrees with snapping is 30") {
    View view = looking({}, 4, 0, -45);
    Ray from = at(view, {1, 0, 0});

    // 37 degrees round Y from +X, toward -Z.
    double angle = 37 * radiansPerDegree;
    Ray to = at(view, {std::cos(angle), 0, -std::sin(angle)});

    Mat4 free = dragged(Mat4{}, {rotating, 1}, from, to, {}, false);
    check(column(free, 0), {std::cos(angle), 0, -std::sin(angle)});

    Mat4 snapped = dragged(Mat4{}, {rotating, 1}, from, to, {.on = true}, false);
    check(column(snapped, 0), {std::sqrt(3.0) / 2, 0, -0.5});
}


TEST_CASE("an edge on Y ring rolls, its near side following the pointer") {
    // The eye is 4 m along Z, level with the ring. An eighth of that is 0.5 m, which is one radian.
    View view = looking({}, 4);

    Mat4 turned =
        dragged(Mat4{}, {rotating, 1}, at(view, {0.1, 0, 0}), at(view, {0.6, 0, 0}), {}, false);

    // The near side is +Z, and it has gone toward +X, where the pointer went.
    check(column(turned, 2), {std::sin(1.0), 0, std::cos(1.0)});
    check(column(turned, 0), {std::cos(1.0), 0, -std::sin(1.0)});
}


TEST_CASE("an edge on X ring rolls down when the pointer goes down") {
    View view = looking({}, 4);

    Mat4 turned =
        dragged(Mat4{}, {rotating, 0}, at(view, {0, 0.2, 0}), at(view, {0, -0.3, 0}), {}, false);

    // The near side, +Z, has gone to -Y.
    check(column(turned, 2), {0, -std::sin(1.0), std::cos(1.0)});
}


TEST_CASE("a ring rolls under a sine of 0.2 and follows its plane above it") {
    // Two points on X, which lies in the ring's plane and in the plane facing the eye. They have
    // no angle between them round Y, and are 0.5 m apart, an eighth of the 4 m to the eye.
    for (auto [sine, rolled] : {std::pair{0.19, 1.0}, std::pair{0.21, 0.0}}) {
        View view = looking({}, 4, 0, -std::asin(sine) / radiansPerDegree);

        Mat4 turned =
            dragged(Mat4{}, {rotating, 1}, at(view, {0.1, 0, 0}), at(view, {0.6, 0, 0}), {}, false);

        check(column(turned, 0), {std::cos(rolled), 0, -std::sin(rolled)});
    }
}


TEST_CASE("a turned and scaled object rotated about the world's Y keeps its scale and origin") {
    Vec3 origin{0.1, 0.2, 0.3};
    Quat facing = about({0, 1, 0}, 20) * about({1, 0, 0}, 30);
    Mat4 start = columns(
        rotate(facing, {2, 0, 0}), rotate(facing, {0, 3, 0}), rotate(facing, {0, 0, 0.5}), origin
    );
    View view = looking(origin, 4, 0, -45);
    Ray from = at(view, origin + Vec3{1, 0, 0});
    Ray to = at(view, origin + Vec3{0, 0, -1});

    Mat4 turned = dragged(start, {rotating, 1}, from, to, {}, false);

    // A quarter turn about Y takes (x, y, z) to (z, y, -x).
    for (int axis = 0; axis < 3; axis++) {
        Vec3 before = column(start, axis);
        check(column(turned, axis), {before.z, before.y, -before.x});
    }

    CHECK(length(column(turned, 0)) == doctest::Approx(2).epsilon(1e-12));
    CHECK(length(column(turned, 1)) == doctest::Approx(3).epsilon(1e-12));
    CHECK(length(column(turned, 2)) == doctest::Approx(0.5).epsilon(1e-12));

    // To the last bit, and about the object's own axis as well.
    CHECK(column(turned, 3) == origin);
    CHECK(column(dragged(start, {rotating, 0}, from, to, {}, true), 3) == origin);
}


TEST_CASE("scaling one axis of a turned object leaves the other two columns alone") {
    Vec3 x{std::sqrt(3.0) / 2, 0, -0.5};
    Mat4 start = columns(x, {0, 1, 0}, {0.5, 0, std::sqrt(3.0) / 2});
    View view = looking({}, 3, 0, -45);

    // Grabbed at 0.5 m and pulled to 0.88 m, 1.76 times as far, which snaps to 1.8.
    Ray from = at(view, x * 0.5);
    Ray to = at(view, x * 0.88);

    Mat4 free = dragged(start, {scaling, 0}, from, to, {}, false);
    check(column(free, 0), x * 1.76);
    CHECK(column(free, 1) == column(start, 1));
    CHECK(column(free, 2) == column(start, 2));
    CHECK(column(free, 3) == column(start, 3));

    Mat4 snapped = dragged(start, {scaling, 0}, from, to, {.on = true}, false);
    check(column(snapped, 0), x * 1.8);
}


TEST_CASE("scaling toward nothing stops at a thousandth") {
    View view = looking({}, 3, 0, -45);
    Ray from = at(view, {0.5, 0, 0});

    // Nearly to the origin, past it, and a share of 0.002, which is still above the floor.
    const std::pair<double, double> drags[]{{0.000001, 0.001}, {-0.5, 0.001}, {0.001, 0.002}};

    for (auto [end, wanted] : drags) {
        Mat4 scaled = dragged(Mat4{}, {scaling, 0}, from, at(view, {end, 0, 0}), {}, false);
        check(column(scaled, 0), {wanted, 0, 0});
    }
}


TEST_CASE("scaleAll doubles for one length pulled right or up") {
    // 4 m from the eye, so the length is 0.5 m.
    View view = looking({}, 4);
    Ray from = at(view, {0, 0, 0});

    for (Vec3 end : {Vec3{0.5, 0, 0}, Vec3{0, 0.5, 0}, Vec3{0.25, 0.25, 0}}) {
        Mat4 grown = dragged(Mat4{}, {scaleAll, 0}, from, at(view, end), {}, false);

        check(column(grown, 0), {2, 0, 0});
        check(column(grown, 1), {0, 2, 0});
        check(column(grown, 2), {0, 0, 2});
    }

    Mat4 shrunk = dragged(Mat4{}, {scaleAll, 0}, from, at(view, {-0.25, 0, 0}), {}, false);
    check(column(shrunk, 0), {0.5, 0, 0});
}


TEST_CASE("scaleAll's right is the camera's from the side, and X from straight above") {
    // Looking along -X, the right of the view is -Z.
    View side = looking({}, 4, 90);
    Mat4 grown =
        dragged(Mat4{}, {scaleAll, 0}, at(side, {}), at(side, {0, 0, -0.5}), {}, false);
    check(column(grown, 1), {0, 2, 0});

    // Looking down, with the world's X to the right, up the screen is -Z.
    View above = looking({}, 4, 0, -90);
    for (Vec3 end : {Vec3{0.5, 0, 0}, Vec3{0, 0, -0.5}}) {
        Mat4 scaled = dragged(Mat4{}, {scaleAll, 0}, at(above, {}), at(above, end), {}, false);
        check(column(scaled, 1), {0, 2, 0});
    }
}


TEST_CASE("scaleAll stops at the floor with its proportions kept and a side of 0 left at 0") {
    // Pulled 0.6 m left of a 0.5 m length is a share of -0.2. The shortest side above 0 is 0.01,
    // so the share stops at 0.1.
    View view = looking({}, 4);
    Ray from = at(view, {0, 0, 0});
    Ray to = at(view, {-0.6, 0, 0});

    Mat4 whole = columns({2, 0, 0}, {0, 0.5, 0}, {0, 0, 0.01});
    Mat4 shrunk = dragged(whole, {scaleAll, 0}, from, to, {}, false);
    check(column(shrunk, 0), {0.2, 0, 0});
    check(column(shrunk, 1), {0, 0.05, 0});
    check(column(shrunk, 2), {0, 0, 0.001});

    Mat4 flat = columns({2, 0, 0}, {0, 0, 0}, {0, 0, 0.01});
    Mat4 still = dragged(flat, {scaleAll, 0}, from, to, {}, false);
    check(column(still, 0), {0.2, 0, 0});
    check(column(still, 1), {0, 0, 0});
    check(column(still, 2), {0, 0, 0.001});
}


TEST_CASE("an object already under a thousandth can grow and can't shrink") {
    Mat4 tiny = columns({0.0005, 0, 0}, {0, 0.0005, 0}, {0, 0, 0.0005});
    View view = looking({}, 4);
    Ray middleRay = at(view, {0, 0, 0});

    CHECK(dragged(tiny, {scaleAll, 0}, middleRay, at(view, {-0.25, 0, 0}), {}, false) == tiny);
    Ray tip = at(view, {0.5, 0, 0});
    CHECK(dragged(tiny, {scaling, 0}, tip, at(view, {0.1, 0, 0}), {}, false) == tiny);

    Mat4 grown = dragged(tiny, {scaleAll, 0}, middleRay, at(view, {0.5, 0, 0}), {}, false);
    check(column(grown, 0), {0.001, 0, 0});
}


TEST_CASE("a column of zeros is dragged along the world's axis") {
    Mat4 flat = columns({0, 0, 0}, {0, 1, 0}, {0, 0, 1});
    View view = looking({}, 2);

    Mat4 moved = dragged(flat, {move, 0}, at(view, {0.2, 0, 0}), at(view, {0.7, 0, 0}), {}, true);

    check(column(moved, 3), {0.5, 0, 0});
}


TEST_CASE("rays level with the axis or the plane, and pointers past the horizon, give start") {
    View view = looking({}, 4, 0, -45);
    Mat4 start = columns({2, 0, 0}, {0, 2, 0}, {0, 0, 2});
    Ray good = at(view, {0.5, 0, 0.5});

    Ray levelWithX{view.position, {1, 0, 0}};
    Ray rising{view.position, unit(Vec3{0, 1, -1})};
    Ray backward{view.position, unit(Vec3{-1, 1, 1})};
    Ray broken{view.position, {std::numeric_limits<double>::quiet_NaN(), 0, -1}};

    CHECK(dragged(start, {move, 0}, good, levelWithX, {}, false) == start);
    CHECK(dragged(start, {move, 0}, levelWithX, good, {}, false) == start);
    CHECK(dragged(start, {move, 0}, good, backward, {}, false) == start);
    CHECK(dragged(start, {scaling, 0}, good, levelWithX, {}, false) == start);

    for (Grip grip : {Grip{slide, 1}, Grip{rotating, 1}}) {
        CHECK(dragged(start, grip, good, levelWithX, {}, false) == start);
        CHECK(dragged(start, grip, good, rising, {}, false) == start);
        CHECK(dragged(start, grip, rising, good, {}, false) == start);
    }

    // An edge on ring and scaleAll use the plane that faces the eye.
    View front = looking({}, 4);
    Ray ahead = at(front, {0.5, 0, 0});
    Ray behind{front.position, {0, 0, 1}};

    CHECK(dragged(start, {rotating, 1}, ahead, behind, {}, false) == start);
    CHECK(dragged(start, {scaleAll, 0}, ahead, behind, {}, false) == start);

    for (Grip::Kind kind : {move, slide, rotating, scaling, scaleAll}) {
        CHECK(dragged(start, {kind, 0}, good, broken, {.on = true}, false) == start);
    }
}


TEST_CASE("a drag that goes nowhere gives start, whatever the grip") {
    Quat facing = about({0, 1, 0}, 25) * about({1, 0, 0}, 10);
    Mat4 start = columns(
        rotate(facing, {2, 0, 0}),
        rotate(facing, {0, 3, 0}),
        rotate(facing, {0, 0, 0.7}),
        {0.1, 0.2, 0.3}
    );
    View view = looking({0.1, 0.2, 0.3}, 4, 40, -35);
    Ray ray = pixelRay(view, 37, -21);

    for (Grip::Kind kind : {none, move, slide, rotating, scaling, scaleAll}) {
        for (bool on : {false, true}) {
            CHECK(dragged(start, {kind, 0}, ray, ray, {.on = on}, true) == start);
        }
    }

    CHECK(dragged(start, {}, ray, pixelRay(view, 100, 100), {}, true) == start);
}
