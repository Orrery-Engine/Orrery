// The gizmo's numbers, each worked out by hand beside its test.
#include "editor/gizmo.h"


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
Ray pixelRay(const View& view, double x, double y) { return {view.position, unit(rotate(view.rotation, {x / focal, y / focal, -1}))}; }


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


bool same(Colour one, Colour two) { return one.red == two.red && one.green == two.green && one.blue == two.blue; }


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


bool isLit(Colour colour) { return same(colour, lit[0]) || same(colour, lit[1]) || same(colour, lit[2]) || same(colour, {1, 1, 1}); }


// The strokes that light up when this grip is hot, which are the grip's own.
std::vector<Overlay::Stroke> strokesOf(const Mat4& pose, const View& view, Grip grip, Grip::Kind tool, bool own = false) {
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

    CHECK(over(pose, view, height, from, scaling, false) == Grip{scaling, 0});
    CHECK(over(pose, view, height, from, scaling, true) == Grip{scaling, 0});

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
            bool usual = same(stroke.colour, plain[0]) || same(stroke.colour, plain[1]) || same(stroke.colour, plain[2]);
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
