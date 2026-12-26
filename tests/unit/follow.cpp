// Where following another maker leads, with the numbers worked out beside each test.
#include "editor/follow.h"
#include "editor/gizmo.h"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>
#include <optional>

using namespace orrery;
using namespace orrery::editor;

namespace {

// My view is 60 degrees and 600 pixels high.
constexpr double angle = 60;
constexpr double height = 600;

// The box round a lamp that stands 1.6 m tall, well away from the world's origin.
const Box lamp{{3, 0, -2}, {3.4, 1.6, -1.6}};

const Orbit mine{{}, 5, 40, -30};


void check(double found, double wanted) { CHECK(std::abs(found - wanted) < 1e-9); }


void check(Vec3 found, Vec3 wanted) {
    check(found.x, wanted.x);
    check(found.y, wanted.y);
    check(found.z, wanted.z);
}


// A person, as presence lists one whose editor has told its camera.
Sighting person(double distance, double tilt) {
    Json camera = Json::Map{
        {"centre", Json::List{1, 2, 3}}, {"distance", distance}, {"turn", 30}, {"tilt", tilt}, {"angle", 90},
    };

    return {.maker = "otis", .camera = camera};
}

} // namespace


TEST_CASE("following a person gives their orbit") {
    auto found = followed(person(4, -45), mine, std::nullopt, angle);
    REQUIRE(found);

    check(found->centre, {1, 2, 3});
    check(found->distance, 4);
    check(found->turn, 30);
    check(found->tilt, -45);

    // Looking down 45 degrees from 4 m puts the camera 4 sin 45 = 2.828427124746190 up and as far
    // out. Turned 30 degrees, half of that is along X and cos 30 of it along Z.
    check(view(*found, angle).position, {2.414213562373095, 4.828427124746190, 5.449489742783178});
}


TEST_CASE("a person's camera is held to the limits of the wheel and the drag") {
    auto found = followed(person(0, 200), mine, std::nullopt, angle);
    REQUIRE(found);

    check(found->distance, 0.05);
    check(found->tilt, 89);

    check(followed(person(-3, -200), mine, std::nullopt, angle)->tilt, -89);
}


TEST_CASE("a person's own orbit wins over the object they last touched") {
    Sighting maker = person(4, -45);
    maker.trail = {Id{1}};

    auto found = followed(maker, mine, lamp, angle);
    REQUIRE(found);

    check(found->centre, {1, 2, 3});
    check(found->distance, 4);
}


TEST_CASE("following an agent frames the object it last touched") {
    Sighting agent{.maker = "wren"};

    auto found = followed(agent, mine, lamp, angle);
    REQUIRE(found);

    // The lamp's longest side is 1.6 m, so 0.8 / (0.6 * tan 30) = 2.309401076758503.
    check(found->distance, 2.309401076758503);
    check(found->turn, 40);
    check(found->tilt, -30);

    // Its middle shows within 1% of the view's height of the view's middle.
    auto middle = pixel(view(*found, angle), height, {3.2, 0.8, -1.8});
    REQUIRE(middle);

    CHECK(std::abs(middle->x) < height / 100);
    CHECK(std::abs(middle->y) < height / 100);
}


TEST_CASE("following an agent that has touched nothing gives nowhere to go") {
    CHECK(!followed(Sighting{.maker = "wren"}, mine, std::nullopt, angle));
}
