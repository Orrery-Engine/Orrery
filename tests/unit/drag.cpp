// The drag's numbers, each worked out by hand beside its test.
#include "editor/drag.h"

#include "core/random.h"
#include "describe/builtin.h"
#include "world/pose.h"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

using namespace orrery;
using namespace orrery::editor;

namespace {

// The view every test uses is 600 pixels high at 60 degrees unless it says otherwise. A metre
// square to it at a depth of one metre is then 300 / tan 30 pixels, and a pixel at a depth of d
// metres is d * tan 30 / 300 metres. An arrow is 90 of them.
constexpr double height = 600;
const double tan30 = std::tan(std::numbers::pi / 6);

constexpr Grip::Kind none = Grip::Kind::none;
constexpr Grip::Kind move = Grip::Kind::move;
constexpr Grip::Kind slide = Grip::Kind::slide;
constexpr Grip::Kind rotating = Grip::Kind::rotate;
constexpr Grip::Kind scaling = Grip::Kind::scale;
constexpr Grip::Kind scaleAll = Grip::Kind::scaleAll;


// A view that stands this far back from a point, turned about Y, then tilted about X, then rolled
// about the way it looks. A negative tilt looks down.
View looking(Vec3 at, double distance, double turn = 0, double tilt = 0, double roll = 0) {
    Quat rotation = about({0, 1, 0}, turn) * about({1, 0, 0}, tilt) * about({0, 0, 1}, roll);

    return {at + rotate(rotation, {0, 0, distance}), rotation};
}


// The ray from the eye through a point of the world.
Ray at(const View& view, Vec3 point) { return {view.position, unit(point - view.position)}; }


// The ray from the eye through a pixel, counted right and up from the middle of the view.
Ray pixelRay(const View& view, double x, double y, double high = height) {
    double focal = high / 2 / tan30;

    return {view.position, unit(rotate(view.rotation, {x / focal, y / focal, -1}))};
}


// Where a point shows, in pixels from the middle. It undoes the camera's turn with the opposite
// turn, which isn't how the gizmo does it.
Vec3 seen(const View& view, Vec3 point) {
    Quat back{-view.rotation.x, -view.rotation.y, -view.rotation.z, view.rotation.w};
    Vec3 local = rotate(back, point - view.position);
    double focal = height / 2 / tan30;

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


void check(Vec3 found, Vec3 wanted) {
    CHECK(std::abs(found.x - wanted.x) < 1e-9);
    CHECK(std::abs(found.y - wanted.y) < 1e-9);
    CHECK(std::abs(found.z - wanted.z) < 1e-9);
}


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
        set(id, {{position.x, position.y, position.z}, {turn.x, turn.y, turn.z, turn.w}, {scale, scale, scale}});

        return id;
    }

    void set(Id id, const Transform& transform) { *world.edit<Transform>(id) = transform; }
};

} // namespace


TEST_CASE("dragging the X arrow one metre moves the pose one metre along X") {
    // Grabbed 0.2 m along the arrow and let go at 1.2 m, so it mustn't jump to the pointer.
    View view = looking({}, 2);
    Ray from = at(view, {0.2, 0, 0});
    Ray to = at(view, {1.2, 0, 0});

    Mat4 moved = dragged(Mat4{}, view, height, {move, 0}, from, to, {}, false);

    check(column(moved, 3), {1, 0, 0});
    check(column(moved, 0), {1, 0, 0});
}


TEST_CASE("with snapping a drag of 0.6 m moves half a metre") {
    // 0.6 is 2.4 steps of 0.25, which rounds to 2.
    View view = looking({}, 2);
    Ray from = at(view, {0.2, 0, 0});
    Ray to = at(view, {0.8, 0, 0});

    Mat4 moved = dragged(Mat4{}, view, height, {move, 0}, from, to, {.on = true}, false);

    check(column(moved, 3), {0.5, 0, 0});
}


TEST_CASE("a turned object dragged along its own X goes where its X points") {
    // Turned 30 degrees about Y, X is (cos 30, 0, -sin 30).
    Vec3 x{std::sqrt(3.0) / 2, 0, -0.5};
    Mat4 pose = columns(x, {0, 1, 0}, {0.5, 0, std::sqrt(3.0) / 2});
    View view = looking({}, 3, 0, -30);

    Mat4 moved = dragged(pose, view, height, {move, 0}, at(view, x * 0.2), at(view, x * 1.2), {}, true);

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

    Mat4 wanted = dragged(start, view, height, {move, 0}, at(view, origin + x * 0.1), at(view, origin + x), {}, true);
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

    check(column(dragged(Mat4{}, view, height, {slide, 1}, from, to, {}, false), 3), {0.62, 0, -0.4});
    check(column(dragged(Mat4{}, view, height, {slide, 1}, from, to, {.on = true}, false), 3), {0.5, 0, -0.5});
}


TEST_CASE("a skewed object's slide snaps along each of its own two axes") {
    // Z leans 45 degrees toward X. A move of 0.62 along it and 0.38 along X snaps to 0.5 of each.
    Vec3 lean = unit(Vec3{1, 0, 1});
    Mat4 pose = columns({1, 0, 0}, {0, 1, 0}, {1, 0, 1});
    View view = looking({}, 4, 0, -50);

    Vec3 start{0.3, 0, 0.3};
    Vec3 end = start + lean * 0.62 + Vec3{0.38, 0, 0};
    Mat4 moved = dragged(pose, view, height, {slide, 1}, at(view, start), at(view, end), {.on = true}, true);

    check(column(moved, 3), lean * 0.5 + Vec3{0.5, 0, 0});
}


TEST_CASE("a quarter turn round Y takes X to -Z and counts as plus 90") {
    View view = looking({}, 4, 0, -45);

    Mat4 turned = dragged(Mat4{}, view, height, {rotating, 1}, at(view, {1, 0, 0}), at(view, {0, 0, -1}), {}, false);

    check(column(turned, 0), {0, 0, -1});
    check(column(turned, 2), {1, 0, 0});
}


TEST_CASE("a rotation of 37 degrees with snapping is 30") {
    View view = looking({}, 4, 0, -45);
    Ray from = at(view, {1, 0, 0});

    // 37 degrees round Y from +X, toward -Z.
    double angle = 37 * radiansPerDegree;
    Ray to = at(view, {std::cos(angle), 0, -std::sin(angle)});

    Mat4 free = dragged(Mat4{}, view, height, {rotating, 1}, from, to, {}, false);
    check(column(free, 0), {std::cos(angle), 0, -std::sin(angle)});

    Mat4 snapped = dragged(Mat4{}, view, height, {rotating, 1}, from, to, {.on = true}, false);
    check(column(snapped, 0), {std::sqrt(3.0) / 2, 0, -0.5});
}


TEST_CASE("an edge on ring pulled 90 pixels turns one radian at any height of view") {
    // The ring's radius is 90 pixels and the eye is level with it.
    View view = looking({}, 4);

    for (double high : {600.0, 1400.0}) {
        Ray from = pixelRay(view, 10, 0, high);
        Ray to = pixelRay(view, 100, 0, high);
        Mat4 turned = dragged(Mat4{}, view, high, {rotating, 1}, from, to, {}, false);

        // The near side is +Z, and it has gone toward +X, where the pointer went.
        check(column(turned, 2), {std::sin(1.0), 0, std::cos(1.0)});
        check(column(turned, 0), {std::cos(1.0), 0, -std::sin(1.0)});
    }
}


TEST_CASE("an edge on X ring rolls down when the pointer goes down") {
    View view = looking({}, 4);
    Ray from = pixelRay(view, 0, 20);
    Ray to = pixelRay(view, 0, -70);

    Mat4 turned = dragged(Mat4{}, view, height, {rotating, 0}, from, to, {}, false);

    // The near side, +Z, has gone to -Y.
    check(column(turned, 2), {0, -std::sin(1.0), std::cos(1.0)});
}


TEST_CASE("a ring rolls under a sine of 0.2 and follows its plane above it") {
    // Two places on X, 90 pixels apart. X lies in the ring's plane and in the plane facing the eye,
    // so rolled it's one radian, and in the ring's plane there's no angle between them round Y.
    for (auto [sine, rolled] : {std::pair{0.19, 1.0}, std::pair{0.21, 0.0}}) {
        View view = looking({}, 4, 0, -std::asin(sine) / radiansPerDegree);
        Ray from = pixelRay(view, 10, 0);
        Ray to = pixelRay(view, 100, 0);

        Mat4 turned = dragged(Mat4{}, view, height, {rotating, 1}, from, to, {}, false);

        check(column(turned, 0), {std::cos(rolled), 0, -std::sin(rolled)});
    }
}


TEST_CASE("a turned and scaled object rotated about the world's Y keeps its scale and origin") {
    Vec3 origin{0.1, 0.2, 0.3};
    Quat facing = about({0, 1, 0}, 20) * about({1, 0, 0}, 30);
    Mat4 start = columns(rotate(facing, {2, 0, 0}), rotate(facing, {0, 3, 0}), rotate(facing, {0, 0, 0.5}), origin);
    View view = looking(origin, 4, 0, -45);
    Ray from = at(view, origin + Vec3{1, 0, 0});
    Ray to = at(view, origin + Vec3{0, 0, -1});

    Mat4 turned = dragged(start, view, height, {rotating, 1}, from, to, {}, false);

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
    CHECK(column(dragged(start, view, height, {rotating, 0}, from, to, {}, true), 3) == origin);
}


TEST_CASE("scaling one axis of a turned object leaves the other two columns alone") {
    Vec3 x{std::sqrt(3.0) / 2, 0, -0.5};
    Mat4 start = columns(x, {0, 1, 0}, {0.5, 0, std::sqrt(3.0) / 2});
    View view = looking({}, 3, 0, -45);

    // Grabbed at 0.5 m and pulled to 0.88 m, 1.76 times as far, which snaps to 1.8.
    Ray from = at(view, x * 0.5);
    Ray to = at(view, x * 0.88);

    Mat4 free = dragged(start, view, height, {scaling, 0}, from, to, {}, false);
    check(column(free, 0), x * 1.76);
    CHECK(column(free, 1) == column(start, 1));
    CHECK(column(free, 2) == column(start, 2));
    CHECK(column(free, 3) == column(start, 3));

    Mat4 snapped = dragged(start, view, height, {scaling, 0}, from, to, {.on = true}, false);
    check(column(snapped, 0), x * 1.8);
}


TEST_CASE("scaling toward nothing stops at a thousandth") {
    View view = looking({}, 3, 0, -45);
    Ray from = at(view, {0.5, 0, 0});

    // Nearly to the origin, past it, and a share of 0.002, which is still above the floor.
    const std::pair<double, double> drags[]{{0.000001, 0.001}, {-0.5, 0.001}, {0.001, 0.002}};

    for (auto [end, wanted] : drags) {
        Mat4 scaled = dragged(Mat4{}, view, height, {scaling, 0}, from, at(view, {end, 0, 0}), {}, false);
        check(column(scaled, 0), {wanted, 0, 0});
    }
}


TEST_CASE("a scale drag takes the object's axes whether own is asked or not") {
    // A quarter turn about Y takes the object's X to the world's -Z. Twice as far is twice as long.
    Mat4 pose = columns({0, 0, -1}, {0, 1, 0}, {1, 0, 0});
    View view = looking({}, 3, 30, -45);
    Ray from = at(view, {0, 0, -0.3});
    Ray to = at(view, {0, 0, -0.6});

    for (bool own : {false, true}) {
        Mat4 scaled = dragged(pose, view, height, {scaling, 0}, from, to, {}, own);
        check(column(scaled, 0), {0, 0, -2});
    }
}


TEST_CASE("scaleAll doubles for 90 pixels pulled right or up") {
    View view = looking({}, 4);
    Ray from = pixelRay(view, 0, 0);

    for (auto [x, y] : {std::pair{90, 0}, std::pair{0, 90}, std::pair{45, 45}}) {
        Ray to = pixelRay(view, x, y);
        Mat4 grown = dragged(Mat4{}, view, height, {scaleAll, 0}, from, to, {}, false);

        check(column(grown, 0), {2, 0, 0});
        check(column(grown, 1), {0, 2, 0});
        check(column(grown, 2), {0, 0, 2});
    }
}


TEST_CASE("scaleAll goes by the screen's right and up however the camera is held") {
    // Tilted to -89, 5 m out, with the object half a metre to the view's right of what it looks
    // at. Then turned a quarter as well, and then rolled. 45 pixels is half an arrow.
    for (auto [turn, roll] : {std::pair{0, 0}, std::pair{90, 0}, std::pair{0, 30}}) {
        View view = looking({}, 5, turn, -89, roll);
        Vec3 origin = rotate(view.rotation, {0.5, 0, 0});
        Vec3 shown = seen(view, origin);
        Ray from = pixelRay(view, shown.x, shown.y);

        const std::pair<Vec3, double> pulls[]{
            {{45, 0, 0}, 1.5},
            {{0, 45, 0}, 1.5},
            {{-45, 0, 0}, 0.5},
            {{0, -45, 0}, 0.5},
        };

        for (auto [pull, share] : pulls) {
            Ray to = pixelRay(view, shown.x + pull.x, shown.y + pull.y);
            Mat4 scaled = dragged(placed(origin), view, height, {scaleAll, 0}, from, to, {}, false);

            check(column(scaled, 0), {share, 0, 0});
        }
    }
}


TEST_CASE("scaleAll stops at the floor with its proportions kept and a side of 0 left at 0") {
    // 108 pixels left is a share of 1 - 108 / 90 = -0.2. The shortest side above 0 is 0.01, so the
    // share stops at 0.1.
    View view = looking({}, 4);
    Ray from = pixelRay(view, 0, 0);
    Ray to = pixelRay(view, -108, 0);

    Mat4 whole = columns({2, 0, 0}, {0, 0.5, 0}, {0, 0, 0.01});
    Mat4 shrunk = dragged(whole, view, height, {scaleAll, 0}, from, to, {}, false);
    check(column(shrunk, 0), {0.2, 0, 0});
    check(column(shrunk, 1), {0, 0.05, 0});
    check(column(shrunk, 2), {0, 0, 0.001});

    Mat4 flat = columns({2, 0, 0}, {0, 0, 0}, {0, 0, 0.01});
    Mat4 still = dragged(flat, view, height, {scaleAll, 0}, from, to, {}, false);
    check(column(still, 0), {0.2, 0, 0});
    check(column(still, 1), {0, 0, 0});
    check(column(still, 2), {0, 0, 0.001});
}


TEST_CASE("an object already under a thousandth can grow and can't shrink") {
    Mat4 tiny = columns({0.0005, 0, 0}, {0, 0.0005, 0}, {0, 0, 0.0005});
    View view = looking({}, 4);
    Ray middle = pixelRay(view, 0, 0);
    Ray left = pixelRay(view, -45, 0);
    Ray right = pixelRay(view, 90, 0);

    CHECK(dragged(tiny, view, height, {scaleAll, 0}, middle, left, {}, false) == tiny);

    Ray tip = at(view, {0.5, 0, 0});
    Ray inward = at(view, {0.1, 0, 0});
    CHECK(dragged(tiny, view, height, {scaling, 0}, tip, inward, {}, false) == tiny);

    Mat4 grown = dragged(tiny, view, height, {scaleAll, 0}, middle, right, {}, false);
    check(column(grown, 0), {0.001, 0, 0});
}


TEST_CASE("an object with no gizmo gives start back") {
    View view = looking({}, 2);

    // Behind the eye, and nearer than the 0.1 m the view starts at. The rays would move it.
    for (double z : {5.0, 1.95}) {
        Mat4 start = placed({0, 0, z});
        Ray from = at(view, {0.01, 0, z});
        Ray to = at(view, {0.02, 0, z});

        CHECK(dragged(start, view, height, {move, 0}, from, to, {}, false) == start);
    }

    Ray from = at(view, {0.2, 0, 0});
    Ray to = at(view, {1.2, 0, 0});
    for (double high : {0.0, -600.0, std::numeric_limits<double>::quiet_NaN()}) {
        CHECK(dragged(Mat4{}, view, high, {move, 0}, from, to, {}, false) == Mat4{});
    }
}


TEST_CASE("a column of zeros is dragged along the world's axis") {
    Mat4 flat = columns({0, 0, 0}, {0, 1, 0}, {0, 0, 1});
    View view = looking({}, 2);

    Mat4 moved = dragged(flat, view, height, {move, 0}, at(view, {0.2, 0, 0}), at(view, {0.7, 0, 0}), {}, true);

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

    CHECK(dragged(start, view, height, {move, 0}, good, levelWithX, {}, false) == start);
    CHECK(dragged(start, view, height, {move, 0}, levelWithX, good, {}, false) == start);
    CHECK(dragged(start, view, height, {move, 0}, good, backward, {}, false) == start);
    CHECK(dragged(start, view, height, {scaling, 0}, good, levelWithX, {}, false) == start);

    for (Grip grip : {Grip{slide, 1}, Grip{rotating, 1}}) {
        CHECK(dragged(start, view, height, grip, good, levelWithX, {}, false) == start);
        CHECK(dragged(start, view, height, grip, good, rising, {}, false) == start);
        CHECK(dragged(start, view, height, grip, rising, good, {}, false) == start);
    }

    // An edge on ring and scaleAll use the plane that faces the eye.
    View front = looking({}, 4);
    Ray ahead = at(front, {0.5, 0, 0});
    Ray behind{front.position, {0, 0, 1}};

    CHECK(dragged(start, front, height, {rotating, 1}, ahead, behind, {}, false) == start);
    CHECK(dragged(start, front, height, {scaleAll, 0}, ahead, behind, {}, false) == start);

    for (Grip::Kind kind : {move, slide, rotating, scaling, scaleAll}) {
        CHECK(dragged(start, view, height, {kind, 0}, good, broken, {.on = true}, false) == start);
    }
}


TEST_CASE("a drag that goes nowhere gives start, whatever the grip") {
    Quat facing = about({0, 1, 0}, 25) * about({1, 0, 0}, 10);
    Mat4 start = columns(rotate(facing, {2, 0, 0}), rotate(facing, {0, 3, 0}), rotate(facing, {0, 0, 0.7}), {0.1, 0.2, 0.3});
    View view = looking({0.1, 0.2, 0.3}, 4, 40, -35);
    Ray ray = pixelRay(view, 37, -21);

    for (Grip::Kind kind : {none, move, slide, rotating, scaling, scaleAll}) {
        for (bool on : {false, true}) {
            CHECK(dragged(start, view, height, {kind, 0}, ray, ray, {.on = on}, true) == start);
        }
    }

    CHECK(dragged(start, view, height, {}, ray, pixelRay(view, 100, 100), {}, true) == start);
}
