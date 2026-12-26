// The camera's numbers, each worked out by hand beside its test.
#include "editor/orbit.h"
#include "editor/gizmo.h"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>

using namespace orrery;
using namespace orrery::editor;

namespace {

// A view here is 600 pixels high, and 60 degrees unless a test says otherwise. A metre square to it
// at a depth of d metres is then 300 / (d * tan 30) pixels.
constexpr double angle = 60;
constexpr double height = 600;
const double tan30 = std::tan(std::numbers::pi / 6);


double cosine(double degrees) { return std::cos(degrees * radiansPerDegree); }


double sine(double degrees) { return std::sin(degrees * radiansPerDegree); }


// An orbit 5 m from the world's origin that looks level along -Z.
Orbit level() { return {{}, 5, 0, 0}; }


void check(double found, double wanted) { CHECK(std::abs(found - wanted) < 1e-9); }


void check(Vec3 found, Vec3 wanted) {
    check(found.x, wanted.x);
    check(found.y, wanted.y);
    check(found.z, wanted.z);
}


void check(const Orbit& found, const Orbit& wanted) {
    check(found.centre, wanted.centre);
    check(found.distance, wanted.distance);
    check(found.turn, wanted.turn);
    check(found.tilt, wanted.tilt);
}


// Where the point shows from this orbit, in pixels right and up from the middle.
Pixel seen(const Orbit& orbit, Vec3 point, double degrees = angle) {
    auto found = pixel(view(orbit, degrees), height, point);
    REQUIRE(found);

    return *found;
}

} // namespace


TEST_CASE("a drag of 360 pixels turns the view a quarter turn") {
    // 360 px at a quarter of a degree each is 90 degrees. Dragged right, the camera goes from +Z
    // round to its left, which is -X.
    Orbit after = turned(level(), 360, 0);

    check(after.turn, -90);
    check(view(after, angle).position, {-5, 0, 0});

    // The level follows the hand, so what's nearer than the centre moves right with it.
    CHECK(seen(turned(level(), 8, 0), {0, 0, 1}).x > 0);
}


TEST_CASE("the view can't be tilted over the top") {
    // Dragged up from level: 352 px is 88 degrees, and 360 px would be 90.
    check(turned(level(), 0, -352).tilt, 88);

    Orbit after = turned(level(), 0, -360);

    // The camera is under the centre, 89 degrees round.
    check(after.tilt, 89);
    check(view(after, angle).position, {0, -5 * sine(89), 5 * cosine(89)});
}


TEST_CASE("tilt stops at -89 as well as 89") {
    // Dragged down, the camera is lifted over the centre.
    Orbit after = turned(level(), 0, 10000);

    check(after.tilt, -89);
    check(view(after, angle).position, {0, 5 * sine(89), 5 * cosine(89)});
}


TEST_CASE("one drag across and down takes the camera left and up") {
    // From turn 0 and tilt -20, 40 px right is -10 degrees of turn and 20 px down is -5 of tilt.
    // At tilt -25 the camera is 5 sin 25 up and 5 cos 25 out, and that's turned 10 degrees to -X.
    Orbit after = turned(Orbit{}, 40, 20);

    check(view(after, angle).position, {-5 * cosine(25) * sine(10), 5 * sine(25), 5 * cosine(25) * cosine(10)});
}


TEST_CASE("a pan right and down moves the centre to the camera's left and up") {
    // A pixel at 5 m is 5 * tan 30 / 300 m. 60 of them are tan 30, and 30 are half that.
    Orbit after = slid(level(), 60, 30, height, angle);

    check(after.centre, {-tan30, tan30 / 2, 0});
    check(view(after, angle).position, {-tan30, tan30 / 2, 5});

    // From +X the camera looks along -X, so its left is +Z.
    Orbit side = level();
    side.turn = 90;

    check(slid(side, 60, 0, height, angle).centre, {0, 0, tan30});
}


TEST_CASE("a pan keeps a point at the centre's depth under the pointer") {
    Orbit orbit{{1, 2, 3}, 7, 33, -41};

    // A point off the middle, in the plane through the centre square to the view.
    Quat facing = view(orbit, angle).rotation;
    Vec3 point = orbit.centre + rotate(facing, {0.7, -0.3, 0});
    Pixel before = seen(orbit, point);

    // 37 px right and 21 px up, where a pixel counts up.
    Pixel after = seen(slid(orbit, 37, -21, height, angle), point);

    check(after.x, before.x + 37);
    check(after.y, before.y + 21);
}


TEST_CASE("a pan in a narrower view keeps the point under the pointer too") {
    Orbit orbit{{1, 2, 3}, 7, 33, -41};

    Quat facing = view(orbit, 35).rotation;
    Vec3 point = orbit.centre + rotate(facing, {0.7, -0.3, 0});
    Pixel before = seen(orbit, point, 35);

    Pixel after = seen(slid(orbit, 37, -21, height, 35), point, 35);

    check(after.x, before.x + 37);
    check(after.y, before.y + 21);
}


TEST_CASE("a pan in a view with no height goes nowhere") { check(slid(Orbit{}, 60, 30, 0, angle), Orbit{}); }


TEST_CASE("ten notches in leave about a third of the distance") {
    // 5 * 0.9^10 = 5 * 0.3486784401
    Orbit after = pushed(level(), 10);

    check(after.distance, 1.7433922005);
    check(view(after, angle).position, {0, 0, 1.7433922005});
}


TEST_CASE("the wheel out undoes the wheel in") { check(pushed(pushed(Orbit{}, 3.5), -3.5), Orbit{}); }


TEST_CASE("the wheel never brings the view closer than 5 cm") {
    // 5 * 0.9^43 = 0.0538763183215 is still outside the limit, and 5 * 0.9^44 = 0.0485 isn't.
    check(pushed(level(), 43).distance, 0.053876318321529);
    check(pushed(level(), 44).distance, 0.05);
    check(pushed(level(), 1000).distance, 0.05);
}


TEST_CASE("the near and far of the view make room for the distance") {
    // At 5 m a View's own 0.1 and 1000 stand.
    View ordinary = view(level(), 45);

    check(ordinary.angle, 45);
    check(ordinary.nearest, 0.1);
    check(ordinary.farthest, 1000);

    // A tenth of 5 cm.
    check(view({{}, 0.05, 0, 0}, angle).nearest, 0.005);

    // Ten times 500 m.
    check(view({{}, 500, 0, 0}, angle).farthest, 5000);
}


TEST_CASE("framing a 1 m box at 60 degrees stands 2.5 m back") {
    // Corner to corner is the square root of 3, and half of it over 0.6 * tan 30 is 2.5.
    Orbit orbit{{}, 5, 30, -20};
    Orbit after = framed(orbit, {{1.5, 2.5, 3.5}, {2.5, 3.5, 4.5}}, angle);

    check(after, {{2, 3, 4}, 2.5, 30, -20});

    // Half of that diagonal, up the view from the middle, is 0.6 of its 300 pixels.
    Vec3 top = after.centre + rotate(view(after, angle).rotation, {0, std::sqrt(3.0) / 2, 0});

    check(seen(after, top).y, 180);
}


TEST_CASE("framing a long thin box goes from corner to corner") {
    // The sides are 4, 0.2 and 0.1 m, so corner to corner is the square root of 16.05. Half of that
    // over 0.6 * tan 30 is the square root of 4.0125 / 0.12 = 33.4375, whichever way it lies.
    double wanted = std::sqrt(33.4375);

    check(framed(level(), {{-2, 0, 0}, {2, 0.1, 0.2}}, angle).distance, wanted);
    check(framed(level(), {{0, -2, 0}, {0.1, 2, 0.2}}, angle).distance, wanted);
    check(framed(level(), {{0, 0, -2}, {0.1, 0.2, 2}}, angle).distance, wanted);
}


TEST_CASE("all eight corners of a framed cube show, however the view is turned") {
    Box cube{{1.5, 2.5, 3.5}, {2.5, 3.5, 4.5}};

    for (double turn : {0.0, 30.0, 45.0, 90.0, 135.0, 225.0, 315.0, -60.0}) {
        for (double tilt : {-89.0, -45.0, -20.0, 0.0, 20.0, 45.0, 89.0}) {
            Orbit after = framed({{}, 5, turn, tilt}, cube, angle);

            // Each of a corner's three bits picks the low or the high side along one axis.
            for (int corner = 0; corner < 8; corner++) {
                Vec3 point{
                    corner & 1 ? cube.most.x : cube.least.x,
                    corner & 2 ? cube.most.y : cube.least.y,
                    corner & 4 ? cube.most.z : cube.least.z,
                };

                // 300 pixels is the edge of the view up and down, and of a square one across.
                Pixel found = seen(after, point);

                CHECK(std::abs(found.x) < height / 2);
                CHECK(std::abs(found.y) < height / 2);
            }
        }
    }
}


TEST_CASE("framing a box with no size stands 5 cm off it") {
    check(framed(level(), {{1, 1, 1}, {1, 1, 1}}, angle), {{1, 1, 1}, 0.05, 0, 0});
}


TEST_CASE("easing gets nine tenths of the way in 0.3 seconds and never overshoots") {
    Orbit from{{}, 5, 0, -20};
    Orbit to{{10, -20, 30}, 15, 100, 30};

    check(eased(from, to, 0.3), {{9, -18, 27}, 14, 90, 25});
    check(eased(from, to, 0), from);
    check(eased(from, to, 1000), to);

    double last = 5;
    for (int frame = 1; frame <= 200; frame++) {
        double distance = eased(from, to, frame * 0.01).distance;
        CHECK(distance >= last);
        CHECK(distance <= 15);
        last = distance;
    }
}


TEST_CASE("easing in three steps lands where one step does") {
    Orbit from{{1, 2, 3}, 5, 350, -20};
    Orbit to{{-4, 0, 9}, 2, 10, 45};

    Orbit stepped = from;
    for (int step = 0; step < 3; step++) {
        stepped = eased(stepped, to, 0.1);
    }

    check(stepped, eased(from, to, 0.3));
}


TEST_CASE("easing from 350 degrees to 10 turns 20 degrees") {
    Orbit from{{}, 5, 350, 0};
    Orbit to{{}, 5, 10, 0};

    check(eased(from, to, 0.3).turn, 368);
    check(eased(from, to, 1000).turn, 370);
}


TEST_CASE("easing from 10 degrees to 350 turns 20 degrees back") {
    Orbit from{{}, 5, 10, 0};
    Orbit to{{}, 5, 350, 0};

    check(eased(from, to, 0.3).turn, -8);
    check(eased(from, to, 1000).turn, -10);
}
