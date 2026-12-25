#include "world/pose.h"
#include "project/files.h"
#include "project/prefab.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

using namespace orrery;

// The brief's tolerance for a trip there and back, where the rounding of each step adds up.
constexpr double tripSlack = 1e-9;

namespace {

struct Scene {
    Schema schema;
    Random random{11};

    Scene() { builtin(schema); }

    // An object with this transform, under the parent or at the top.
    Id placed(World& world, const Transform& transform, Id parent = {}) {
        Id id = Id::make(Id::Kind::object, random);
        world.create(id, "Thing", parent);
        world.add(id, "transform");
        *world.edit<Transform>(id) = transform;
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


// The largest difference between a cell of one matrix and the same cell of the other. NaN counts as
// endlessly far.
static double apart(const Mat4& left, const Mat4& right) {
    double worst = 0;
    for (int index = 0; index < 16; index++) {
        double difference = std::abs(left.cell[index] - right.cell[index]);
        worst = std::isnan(difference) ? HUGE_VAL : std::max(worst, difference);
    }

    return worst;
}


// The largest difference between one number of one transform and the same number of the other.
static double apart(const Transform& left, const Transform& right) {
    double worst = 0;
    for (int index = 0; index < 4; index++) {
        worst = std::max(worst, std::abs(left.rotation[index] - right.rotation[index]));
    }

    for (int index = 0; index < 3; index++) {
        worst = std::max(worst, std::abs(left.position[index] - right.position[index]));
        worst = std::max(worst, std::abs(left.scale[index] - right.scale[index]));
    }

    return worst;
}


// Whether every number in the transform is one a file can hold.
static bool finite(const Transform& transform) {
    auto good = [](double each) { return std::isfinite(each); };

    bool placed = std::ranges::all_of(transform.position, good);
    bool turned = std::ranges::all_of(transform.rotation, good);
    bool sized = std::ranges::all_of(transform.scale, good);

    return placed && turned && sized;
}


TEST_CASE_FIXTURE(Scene, "a child's pose goes through its parent's turn and move") {
    World world(schema);
    Id parent = placed(world, transform({0, 0, 5}, {0, 90, 0}));
    Id child = placed(world, transform({1, 0, 0}), parent);
    CHECK(length(pose(world, child) * Vec3{} - Vec3{0, 0, 4}) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "a transform scales, then turns, then moves") {
    Mat4 matrix = local(transform({10, 0, 0}, {0, 90, 0}, {2, 1, 1}));
    CHECK(length(matrix * Vec3{1, 0, 0} - Vec3{10, 0, -2}) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "a rotation saved with a length other than 1 turns by the same amount") {
    Transform twice = transform({}, {10, 20, 30});
    for (double& each : twice.rotation) {
        each *= 2;
    }

    CHECK(apart(local(twice), local(transform({}, {10, 20, 30}))) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "an object with no transform poses as its parent") {
    World world(schema);
    Id parent = placed(world, transform({1, 2, 3}, {10, 20, 30}, {2, 2, 2}));
    Id child = Id::make(Id::Kind::object, random);
    world.create(child, "Folder", parent);
    CHECK(pose(world, child) == pose(world, parent));
}


TEST_CASE_FIXTURE(Scene, "asking for the pose of an object that isn't there throws") {
    World world(schema);
    CHECK_THROWS_AS(pose(world, Id::make(Id::Kind::object, random)), std::out_of_range);
    CHECK_THROWS_AS(pose(world, Id{}), std::out_of_range);
}


TEST_CASE_FIXTURE(Scene, "under undoes pose") {
    World world(schema);
    Id parent = placed(world, transform({3, -4, 5}, {15, 70, -25}, {2, 2, 2}));
    Transform given = transform({1, 2, 3}, {40, -50, 60}, {0.5, 3, 1.5});
    Id child = placed(world, given, parent);
    CHECK(apart(under(world, parent, pose(world, child)), given) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "under an empty parent the pose is the transform") {
    World world(schema);
    Transform given = transform({1, 2, 3}, {40, -50, 60}, {0.5, 3, 1.5});
    CHECK(apart(under(world, Id{}, local(given)), given) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "a turn of any size reads back from its matrix") {
    World world(schema);
    // Half turns and near half turns put each of the quaternion's four parts in the lead in turn.
    for (Vec3 degrees :
         {Vec3{180, 0, 0}, Vec3{0, 180, 0}, Vec3{0, 0, 180}, Vec3{170, 5, -5}, Vec3{5, 170, -5}, Vec3{-5, 5, 170}, Vec3{90, 90, 90}}) {
        Mat4 wanted = local(transform({}, degrees));
        Transform read = under(world, Id{}, wanted);
        CHECK(apart(local(read), wanted) < tripSlack);
        CHECK(read.rotation[3] >= 0);
    }

    // A half turn about a tilted axis leaves w as nothing but rounding, so it can't be divided by.
    Quat half = about({1, 2, 3}, 180);
    Mat4 wanted = local({{0, 0, 0}, {half.x, half.y, half.z, half.w}, {1, 1, 1}});
    CHECK(apart(local(under(world, Id{}, wanted)), wanted) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "a mirrored object keeps its pose with the minus on X") {
    World world(schema);
    Id parent = placed(world, transform({1, 0, 0}, {0, 30, 0}));
    Id child = placed(world, transform({2, 3, 4}, {10, 20, 30}, {2, -1, 3}), parent);
    Mat4 before = pose(world, child);

    *world.edit<Transform>(child) = under(world, parent, before);

    CHECK(world.edit<Transform>(child)->scale[0] < 0);
    CHECK(world.edit<Transform>(child)->scale[1] > 0);
    CHECK(apart(pose(world, child), before) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "a scale of 0 on any of the axes keeps the pose and stays finite") {
    World world(schema);
    for (Vec3 scale :
         {Vec3{0, 2, 3}, Vec3{2, 0, 3}, Vec3{2, 3, 0}, Vec3{2, 0, 0}, Vec3{0, 2, 0}, Vec3{0, 0, 2}, Vec3{0, 0, 0}, Vec3{-2, 1, 0}}) {
        Mat4 wanted = local(transform({1, 2, 3}, {10, 20, 30}, scale));
        Transform read = under(world, Id{}, wanted);
        CHECK(finite(read));
        CHECK(apart(local(read), wanted) < tripSlack);
    }
}


TEST_CASE_FIXTURE(Scene, "an object scaled to nothing comes back with no rotation") {
    World world(schema);
    Mat4 wanted = local(transform({1, 2, 3}, {10, 20, 30}, {0, 0, 0}));
    Transform read = under(world, Id{}, wanted);
    CHECK(apart(read, transform({1, 2, 3}, {}, {0, 0, 0})) == 0);
}


TEST_CASE_FIXTURE(Scene, "under a parent flattened to 0 the pose itself comes back") {
    World world(schema);
    Id parent = placed(world, transform({5, 5, 5}, {10, 20, 30}, {0, 1, 1}));
    Transform given = transform({1, 2, 3}, {40, 50, 60}, {2, 2, 2});
    CHECK(apart(under(world, parent, local(given)), given) < tripSlack);
}


TEST_CASE_FIXTURE(Scene, "rounding noise leaves a huge or a long number as it is") {
    World world(schema);
    Transform read = under(world, Id{}, local(transform({1e300, -123456789.125, 1.0 / 3})));
    CHECK(read.position[0] == 1e300);
    CHECK(read.position[1] == -123456789.125);
    CHECK(read.position[2] == 1.0 / 3);
}


TEST_CASE_FIXTURE(Scene, "moving an object under a parent and back leaves its file's bytes alone") {
    World world(schema);
    Migrations migrations;
    Id parent = placed(world, transform({0.3, -7.7, 2.9}, {17.3, 41.9, -63.1}, {3, 3, 3}));
    Id child = placed(world, transform({1.25, 2.2, 3.3}));
    std::string before = writeObject(take(world, child, migrations).value());

    Transform inside = under(world, parent, pose(world, child));
    REQUIRE(world.reparent(child, parent).ok());
    *world.edit<Transform>(child) = inside;

    Transform outside = under(world, Id{}, pose(world, child));
    REQUIRE(world.reparent(child, Id{}).ok());
    *world.edit<Transform>(child) = outside;

    CHECK(writeObject(take(world, child, migrations).value()) == before);
}


TEST_CASE_FIXTURE(Scene, "skew is dropped, and the position and a whole rotation are kept") {
    World world(schema);
    Id parent = placed(world, transform({1, 2, 3}, {0, 30, 0}, {3, 1, 0.5}));
    Id child = placed(world, transform({4, 5, 6}, {20, 40, 60}), parent);
    Mat4 wanted = pose(world, child);

    Transform read = under(world, Id{}, wanted);

    auto [x, y, z, w] = read.rotation;
    CHECK(finite(read));
    CHECK(std::abs(std::hypot(std::hypot(x, y), std::hypot(z, w)) - 1) < tripSlack);
    CHECK(length(local(read) * Vec3{} - wanted * Vec3{}) < tripSlack);
    // A transform that could hold the skew would give the same matrix, and there'd be none to drop.
    CHECK(apart(local(read), wanted) > 0.1);
}


// Within 10 m only. Further out a few trips in a hundred can still change a position.
TEST_CASE_FIXTURE(Scene, "trips under a parent and back within 10 m leave the file alone") {
    Migrations migrations;
    // A whole number from -most to most, the same on every run.
    auto whole = [&](int most) { return int(random.next() % (2 * most + 1)) - most; };
    // To a millimetre, as somebody would type it.
    auto metres = [&] { return whole(10000) / 1000.0; };
    auto degrees = [&] { return whole(1800) / 10.0; };
    int changed = 0;

    for (int trip = 0; trip < 300; trip++) {
        double size = (1 + random.next() % 100) / 10.0;

        World world(schema);
        Transform turned = transform({metres(), metres(), metres()}, {degrees(), degrees(), degrees()}, {size, size, size});
        Id parent = placed(world, turned);
        Id child = placed(world, transform({metres(), metres(), metres()}));
        std::string before = writeObject(take(world, child, migrations).value());

        Transform inside = under(world, parent, pose(world, child));
        REQUIRE(world.reparent(child, parent).ok());
        *world.edit<Transform>(child) = inside;

        Transform outside = under(world, Id{}, pose(world, child));
        REQUIRE(world.reparent(child, Id{}).ok());
        *world.edit<Transform>(child) = outside;

        changed += writeObject(take(world, child, migrations).value()) != before;
    }

    CHECK(changed == 0);
}


TEST_CASE_FIXTURE(Scene, "an object a hundred levels deep poses without running out of stack") {
    World world(schema);
    Id last;
    for (int level = 0; level < depthLimit; level++) {
        last = placed(world, transform({1, 0, 0}), last);
    }

    CHECK(pose(world, last) * Vec3{} == Vec3{depthLimit, 0, 0});
}


TEST_CASE_FIXTURE(Scene, "an object inside a prefab's instance poses as a plain one does") {
    Id root = Id::parse("e_7f3k2m9q4d1x").value();
    Id arm = Id::parse("e_3c5g7j9m1p2r").value();
    Id hand = Id::parse("e_2b8d1x0c9k3m").value();

    // The same three levels, as a prefab and as plain objects.
    Transform placing = transform({4, 5, 6}, {0, 35, 0});
    Transform reaching = transform({1, 0, 0}, {10, 20, 30}, {2, 2, 2});
    Transform holding = transform({0, 1, 0}, {40, 0, 0});

    World scratch(schema);
    Migrations migrations;
    auto stored = [&](const Transform& held, Id own, Id parent) {
        Record record = take(scratch, placed(scratch, held), migrations).value();
        record.id = own;
        record.parent = parent;
        return record;
    };
    Prefab prefab{Id::parse("p_4n8t1v6w2y5z").value(), "Arm", root, {}};
    prefab.objects[root] = stored(placing, root, {});
    prefab.objects[arm] = stored(reaching, arm, root);
    prefab.objects[hand] = stored(holding, hand, arm);

    // An instance's file has overrides where a plain object has components.
    World world(schema);
    Record instance = stored({}, Id::make(Id::Kind::object, random), {});
    instance.prefab = prefab.id;
    instance.overrides = Json::Map();
    instance.components.clear();
    REQUIRE(place(world, prefab, instance).ok());

    Id plain = placed(world, placing);
    Id plainArm = placed(world, reaching, plain);
    Id plainHand = placed(world, holding, plainArm);

    CHECK(pose(world, derive(instance.id, hand)) == pose(world, plainHand));
}
