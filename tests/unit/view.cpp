#include "world/view.h"
#include "project/files.h"
#include "project/prefab.h"
#include "world/overlay.h"
#include "world/pose.h"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <string>

using namespace orrery;

// How far a direction or a position may be from the one worked out by hand.
constexpr double slack = 1e-12;

namespace {

struct Scene {
    Schema schema;
    Random random{23};

    Scene() { builtin(schema); }

    // An object with a transform, under the parent or at the top.
    Id placed(World& world, const Transform& transform, Id parent = {}) {
        Id id = Id::make(Id::Kind::object, random);
        world.create(id, "Thing", parent);
        world.add(id, "transform");
        *world.edit<Transform>(id) = transform;
        return id;
    }

    // The same with a camera on it.
    Id camera(World& world, const Transform& transform, Id parent = {}) {
        Id id = placed(world, transform, parent);
        world.add(id, "camera");
        return id;
    }
};

} // namespace


// A transform from a position, degrees about X, Y and Z, and a scale.
static Transform transform(Vec3 position, Vec3 degrees = {}, Vec3 scale = {1, 1, 1}) {
    Quat turn = rotation(degrees);

    return {
        {position.x, position.y, position.z},
        {turn.x, turn.y, turn.z, turn.w},
        {scale.x, scale.y, scale.z},
    };
}


// Whether two vectors are the same to within the slack. NaN is never near anything.
static bool near(Vec3 left, Vec3 right) { return length(left - right) <= slack; }


// The view of a camera that sees 90 degrees from the origin, so half its height one unit ahead is 1.
static View square() {
    View view;
    view.angle = 90;
    return view;
}


TEST_CASE("a camera with no turn looks down minus Z") {
    Ray ray = through(View{}, 0.5, 0.5, 16.0 / 9);

    CHECK(ray.from == Vec3{});
    CHECK(ray.along == Vec3{0, 0, -1});
}


TEST_CASE("the top left ray of a square 90 degree view leans up and left") {
    Ray ray = through(square(), 0, 0, 1);

    CHECK(near(ray.along, Vec3{-1, 1, -1} / std::sqrt(3.0)));
}


TEST_CASE("a wide picture's corners reach further sideways than up") {
    double aspect = 16.0 / 9;
    double size = std::sqrt(418.0);

    CHECK(near(through(square(), 0, 0, aspect).along, Vec3{-16, 9, -9} / size));
    CHECK(near(through(square(), 1, 0, aspect).along, Vec3{16, 9, -9} / size));
    CHECK(near(through(square(), 0, 1, aspect).along, Vec3{-16, -9, -9} / size));
    CHECK(near(through(square(), 1, 1, aspect).along, Vec3{16, -9, -9} / size));
}


TEST_CASE("a tall picture's corners reach further up than sideways") {
    CHECK(near(through(square(), 0, 0, 0.5).along, Vec3{-1, 2, -2} / 3));
    CHECK(near(through(square(), 1, 0, 0.5).along, Vec3{1, 2, -2} / 3));
    CHECK(near(through(square(), 0, 1, 0.5).along, Vec3{-1, -2, -2} / 3));
    CHECK(near(through(square(), 1, 1, 0.5).along, Vec3{1, -2, -2} / 3));
}


TEST_CASE_FIXTURE(Scene, "a moved and turned camera's rays start there and turn with it") {
    World world(schema);
    Id id = camera(world, transform({1, 2, 3}, {0, 90, 0}));
    world.edit<Camera>(id)->angle = 90;

    Ray corner = through(view(world, id).value(), 0, 0, 1);

    CHECK(corner.from == Vec3{1, 2, 3});
    CHECK(near(corner.along, Vec3{-1, 1, 1} / std::sqrt(3.0)));
}


TEST_CASE_FIXTURE(Scene, "a camera under a turned parent looks where the parent turned it") {
    World world(schema);
    Id parent = placed(world, transform({10, 0, 0}, {0, 90, 0}));
    Id id = camera(world, transform({0, 0, -2}), parent);

    View seen = view(world, id).value();

    CHECK(near(seen.position, {8, 0, 0}));
    CHECK(near(through(seen, 0.5, 0.5, 1).along, {-1, 0, 0}));
}


TEST_CASE_FIXTURE(Scene, "a camera inside a prefab's instance sees as a plain one does") {
    Id root = Id::parse("e_7f3k2m9q4d1x").value();
    Id arm = Id::parse("e_3c5g7j9m1p2r").value();
    Id hand = Id::parse("e_2b8d1x0c9k3m").value();

    // The same three levels, as a prefab and as plain objects, with the camera in the hand.
    Transform placing = transform({4, 5, 6}, {0, 35, 0});
    Transform reaching = transform({1, 0, 0}, {10, 20, 30}, {2, 2, 2});
    Transform holding = transform({0, 1, 0}, {40, 0, 0});
    Camera lens{35, 0.25, 80, 9};

    World scratch(schema);
    Migrations migrations;
    auto stored = [&](Id made, Id own, Id parent) {
        Record record = take(scratch, made, migrations).value();
        record.id = own;
        record.parent = parent;
        return record;
    };
    Id held = camera(scratch, holding);
    *scratch.edit<Camera>(held) = lens;

    Prefab prefab{Id::parse("p_4n8t1v6w2y5z").value(), "Arm", root, {}};
    prefab.objects[root] = stored(placed(scratch, placing), root, {});
    prefab.objects[arm] = stored(placed(scratch, reaching), arm, root);
    prefab.objects[hand] = stored(held, hand, arm);

    // An instance's file has overrides where a plain object has components.
    World world(schema);
    Record instance = stored(placed(scratch, {}), Id::make(Id::Kind::object, random), {});
    instance.prefab = prefab.id;
    instance.overrides = Json::Map();
    instance.components.clear();
    REQUIRE(place(world, prefab, instance).ok());

    Id plain = placed(world, placing);
    Id plainArm = placed(world, reaching, plain);
    Id plainHand = camera(world, holding, plainArm);
    *world.edit<Camera>(plainHand) = lens;

    View inside = view(world, derive(instance.id, hand)).value();
    View outside = view(world, plainHand).value();

    CHECK(inside.position == outside.position);
    CHECK(inside.rotation == outside.rotation);
    CHECK(inside.angle == outside.angle);
    CHECK(inside.nearest == outside.nearest);
    CHECK(inside.farthest == outside.farthest);
    CHECK(inside.exposure == outside.exposure);
}


TEST_CASE_FIXTURE(Scene, "a view has the camera's angle, limits and exposure") {
    World world(schema);
    Id id = camera(world, {});
    *world.edit<Camera>(id) = {35, 0.25, 80, 9};

    View seen = view(world, id).value();

    CHECK(seen.angle == 35);
    CHECK(seen.nearest == 0.25);
    CHECK(seen.farthest == 80);
    CHECK(seen.exposure == 9);
}


TEST_CASE_FIXTURE(Scene, "a camera with no transform looks from the origin down minus Z") {
    World world(schema);
    Id id = Id::make(Id::Kind::object, random);
    world.create(id, "Eye");
    world.add(id, "camera");

    View seen = view(world, id).value();

    CHECK(seen.position == Vec3{});
    CHECK(seen.rotation == Quat{});
}


TEST_CASE_FIXTURE(Scene, "a camera under a mirrored parent looks where the parent's -Z points") {
    World world(schema);
    Id across = placed(world, transform({}, {0, 90, 0}, {-1, 1, 1}));
    Id along = placed(world, transform({}, {0, 90, 0}, {1, 1, -1}));

    View first = view(world, camera(world, {}, across)).value();
    View second = view(world, camera(world, {}, along)).value();

    CHECK(near(through(first, 0.5, 0.5, 1).along, {-1, 0, 0}));
    CHECK(near(through(second, 0.5, 0.5, 1).along, {1, 0, 0}));
}


TEST_CASE_FIXTURE(Scene, "a camera under a parent scaled to nothing still gives numbers") {
    World world(schema);
    Id parent = placed(world, transform({1, 2, 3}, {0, 90, 0}, {0, 0, 0}));

    View seen = view(world, camera(world, transform({4, 5, 6}), parent)).value();
    Ray ray = through(seen, 0, 0, 1);

    CHECK(seen.position == Vec3{1, 2, 3});
    CHECK(std::isfinite(length(ray.along)));
}


TEST_CASE_FIXTURE(Scene, "a view of an object that isn't there is refused") {
    World world(schema);

    Error error = view(world, Id::parse("e_222222222222").value()).error();

    CHECK(error.code == "notFound");
    CHECK(error.path == "camera");
    CHECK_FALSE(error.detail.empty());
}


TEST_CASE_FIXTURE(Scene, "a view through an object with no camera is refused") {
    World world(schema);

    Error error = view(world, placed(world, {})).error();

    CHECK(error.code == "mismatch");
    CHECK(error.path == "camera");
    CHECK(error.want == "an object with a camera");
    CHECK_FALSE(error.detail.empty());
}


TEST_CASE_FIXTURE(Scene, "a camera whose farthest isn't beyond its nearest is refused") {
    World world(schema);
    Id id = camera(world, {});
    double nan = std::numeric_limits<double>::quiet_NaN();

    // Nearest and then farthest: under, equal, and a NaN as a game's system might leave one.
    for (auto [nearest, farthest] : {std::pair{5.0, 1.0}, std::pair{5.0, 5.0}, std::pair{nan, 10.0}, std::pair{0.1, nan}}) {
        CAPTURE(nearest);
        CAPTURE(farthest);
        world.edit<Camera>(id)->nearest = nearest;
        world.edit<Camera>(id)->farthest = farthest;

        auto seen = view(world, id);

        REQUIRE_FALSE(seen.ok());
        CHECK(seen.error().code == "range");
        CHECK(seen.error().path == "camera.farthest");
        CHECK(seen.error().want == "more than camera.nearest");
        CHECK_FALSE(seen.error().detail.empty());
    }
}


TEST_CASE("a stroke with nothing said is white, 1.5 wide and drawn through") {
    Overlay overlay;
    Overlay::Stroke stroke;

    CHECK(overlay.strokes.empty());
    CHECK(overlay.outlines.empty());
    CHECK(stroke.colour.red == 1);
    CHECK(stroke.colour.green == 1);
    CHECK(stroke.colour.blue == 1);
    CHECK(stroke.colour.alpha == 1);
    CHECK(stroke.width == 1.5);
    CHECK(stroke.through);
}
