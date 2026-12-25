#include "editor/fields.h"

#include "core/maths.h"
#include "describe/builtin.h"

#include <doctest/doctest.h>

#include <cmath>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::editor;

namespace {

// A game's own component, with a turned rotation to start from and a name of two words.
struct Door {
    double openAngle = 90;
    bool locked = false;
    std::string sign = "Private";
    int creaks = 2;
    double hinge[4]{0.5, 0.5, 0.5, 0.5};
    Id opens;
};

// A second one, for a name with a capital in it.
struct Hatch {
    bool locked = false;
};

struct Scene {
    Schema schema;
    Random random{47};
    World world{schema};

    Scene() {
        builtin(schema);

        auto openAngle = field("openAngle", &Door::openAngle);
        openAngle.unit = "degrees";
        schema.add<Door>("door", "",
                         {
                             openAngle,
                             field("locked", &Door::locked),
                             field("sign", &Door::sign),
                             field("creaks", &Door::creaks),
                             quat("hinge", &Door::hinge),
                             field("opens", &Door::opens),
                         });
        schema.add<Hatch>("trapDoor", "", {field("locked", &Hatch::locked)});
    }

    // A new object at the top with these components.
    Id with(const std::vector<std::string>& components) {
        Id id = Id::make(Id::Kind::object, random);
        REQUIRE(world.create(id, "Thing").ok());

        for (const auto& component : components) {
            REQUIRE(world.add(id, component).ok());
        }

        return id;
    }

    // Puts the value straight into the world.
    void set(Id id, const char* component, const char* field, const Json& value) {
        auto written = world.set(id, component, field, value);
        REQUIRE(written.ok());
    }
};

} // namespace


using Names = std::vector<std::string>;


// The one entry for this field.
static Entry entry(const std::vector<Entry>& listed, const std::string& field) {
    for (const auto& each : listed) {
        if (each.field == field) {
            return each;
        }
    }

    FAIL("No entry for " << field);
    return {};
}


// Each entry as its component and field.
static Names named(const std::vector<Entry>& listed) {
    Names names;

    for (const auto& each : listed) {
        names.push_back(each.component + "." + each.field);
    }

    return names;
}


// A quaternion as a world holds it.
static Json four(Quat turn) { return Json::List{turn.x, turn.y, turn.z, turn.w}; }


// The three angles an entry shows.
static Vec3 three(const Json& value) {
    REQUIRE(value.asList().size() == 3);
    return {value[0].asNumber(), value[1].asNumber(), value[2].asNumber()};
}


// Whether two rotations of length 1 turn an object the same way, to 1e-9.
static bool alike(Quat one, Quat other) {
    double dot = one.x * other.x + one.y * other.y + one.z * other.z + one.w * other.w;
    double sign = dot < 0 ? -1 : 1;

    Quat gap{
        one.x - sign * other.x,
        one.y - sign * other.y,
        one.z - sign * other.z,
        one.w - sign * other.w,
    };

    return std::hypot(std::hypot(gap.x, gap.y), std::hypot(gap.z, gap.w)) < 1e-9;
}


// Checks each of the three angles to 1e-9.
static void checkAngles(const Json& value, Vec3 expected) {
    Vec3 shown = three(value);

    CHECK(std::abs(shown.x - expected.x) < 1e-9);
    CHECK(std::abs(shown.y - expected.y) < 1e-9);
    CHECK(std::abs(shown.z - expected.z) < 1e-9);
}


TEST_CASE_FIXTURE(Scene, "a lamp's entries are its transform then its light") {
    Id lamp = with({"light", "transform"});

    auto listed = entries(world, lamp);

    Names expected{"transform.position", "transform.rotation", "transform.scale"};
    expected.insert(expected.end(), {"light.colour", "light.cone", "light.kind"});
    expected.insert(expected.end(), {"light.lumens", "light.lux"});
    REQUIRE(named(listed) == expected);
    CHECK(entry(listed, "position").value == Json(Json::List{0.0, 0.0, 0.0}));
    CHECK(entry(listed, "position").unit == "m");
    CHECK(entry(listed, "rotation").unit == "degrees");
    CHECK(entry(listed, "rotation").kind == Field::Kind::quat);
    CHECK(entry(listed, "kind").value == Json("point"));
    CHECK(entry(listed, "kind").kind == Field::Kind::choice);
    CHECK(entry(listed, "lux").unit == "lux");

    for (const auto& each : listed) {
        CHECK_FALSE(each.set);
    }
}


TEST_CASE_FIXTURE(Scene, "a camera's and a mesh's entries carry their units") {
    Id thing = with({"mesh", "camera"});

    auto listed = entries(world, thing);

    Names expected{"camera.angle", "camera.exposure", "camera.farthest", "camera.nearest"};
    expected.push_back("mesh.model");
    REQUIRE(named(listed) == expected);
    CHECK(entry(listed, "angle").unit == "degrees");
    CHECK(entry(listed, "exposure").unit == "EV");
    CHECK(entry(listed, "farthest").unit == "m");
    CHECK(entry(listed, "nearest").unit == "m");
    CHECK(entry(listed, "model").unit == "");
    CHECK(entry(listed, "model").kind == Field::Kind::ref);
}


TEST_CASE_FIXTURE(Scene, "a game's own component sits by name after the transform") {
    Id thing = with({"transform", "light", "door", "camera"});

    auto listed = entries(world, thing);

    Names components;
    for (const auto& each : listed) {
        if (components.empty() || components.back() != each.component) {
            components.push_back(each.component);
        }
    }
    CHECK(components == Names{"transform", "camera", "door", "light"});
}


TEST_CASE_FIXTURE(Scene, "a game's own fields come out with labels, kinds and values") {
    Id thing = with({"door"});

    auto listed = entries(world, thing);

    Names expected{"door.creaks", "door.hinge", "door.locked"};
    expected.insert(expected.end(), {"door.openAngle", "door.opens", "door.sign"});
    REQUIRE(named(listed) == expected);

    Entry angle = entry(listed, "openAngle");
    CHECK(angle.label == "Open angle");
    CHECK(angle.unit == "degrees");
    CHECK(angle.kind == Field::Kind::number);
    CHECK(angle.value == Json(90.0));
    CHECK(entry(listed, "creaks").label == "Creaks");
    CHECK(entry(listed, "creaks").value == Json(2));
    CHECK(entry(listed, "creaks").kind == Field::Kind::integer);
    CHECK(entry(listed, "locked").value == Json(false));
    CHECK(entry(listed, "locked").kind == Field::Kind::boolean);
    CHECK(entry(listed, "sign").value == Json("Private"));
    CHECK(entry(listed, "sign").kind == Field::Kind::text);
    CHECK(entry(listed, "opens").value.isNull());
    CHECK(entry(listed, "opens").kind == Field::Kind::ref);

    // Half of each, which is a quarter turn about Z and then one about Y.
    CHECK(entry(listed, "hinge").kind == Field::Kind::quat);
    checkAngles(entry(listed, "hinge").value, {0, 90, 90});

    for (const auto& each : listed) {
        CHECK_FALSE(each.set);
    }
}


TEST_CASE_FIXTURE(Scene, "a quarter turn shows as 90 degrees about Y") {
    Id thing = with({"transform"});
    // The sine and cosine of 45 degrees, which are both the root of a half.
    double half = std::sqrt(0.5);
    set(thing, "transform", "rotation", four({0, half, 0, half}));

    checkAngles(entry(entries(world, thing), "rotation").value, {0, 90, 0});
}


TEST_CASE_FIXTURE(Scene, "turns about all three axes show as the angles that made them") {
    Id thing = with({"transform"});
    Quat turn = rotation({20, 35, -50});
    set(thing, "transform", "rotation", four(turn));

    Json shown = entry(entries(world, thing), "rotation").value;

    checkAngles(shown, {20, 35, -50});
    CHECK(alike(rotation(three(shown)), turn));
}


TEST_CASE_FIXTURE(Scene, "angles read off a rotation and typed back don't turn the object") {
    Id thing = with({"transform"});
    // Straight up and down, a hair short of it, past it, and every axis well round.
    std::vector<Vec3> typed{
        {90, 30, 20}, {-90, 30, 20}, {89.9999999, 30, 20}, {120, 10, 5}, {-170, -135, 179},
    };

    for (Vec3 degrees : typed) {
        Quat turn = rotation(degrees);
        set(thing, "transform", "rotation", four(turn));

        Vec3 shown = three(entry(entries(world, thing), "rotation").value);

        CHECK(alike(rotation(shown), turn));
    }
}


TEST_CASE_FIXTURE(Scene, "looking straight up or down puts the whole turn on Y") {
    Id thing = with({"transform"});

    // With X at 90 a turn about Z undoes one about Y, and at -90 it adds to it.
    set(thing, "transform", "rotation", four(rotation({90, 30, 20})));
    checkAngles(entry(entries(world, thing), "rotation").value, {90, 10, 0});

    set(thing, "transform", "rotation", four(rotation({-90, 30, 20})));
    checkAngles(entry(entries(world, thing), "rotation").value, {-90, 50, 0});
}


TEST_CASE_FIXTURE(Scene, "no rotation in any of its forms isn't set") {
    Id thing = with({"transform"});

    for (Quat none : {Quat{0, 0, 0, 1}, Quat{0, 0, 0, -1}, Quat{0, 0, 0, 0}, Quat{0, 0, 0, 3}}) {
        set(thing, "transform", "rotation", four(none));

        Entry shown = entry(entries(world, thing), "rotation");

        CHECK_FALSE(shown.set);
        checkAngles(shown.value, {0, 0, 0});
    }

    // A thousandth of a degree is a turn.
    set(thing, "transform", "rotation", four(rotation({0, 0.001, 0})));
    CHECK(entry(entries(world, thing), "rotation").set);
}


TEST_CASE_FIXTURE(Scene, "a game's rotation is set when it differs from where it starts") {
    Id thing = with({"door"});

    // The last is a third of a turn about the diagonal, which is the same rotation worked out
    // another way, so its last digits differ.
    for (Quat same : {Quat{-0.5, -0.5, -0.5, -0.5}, Quat{2, 2, 2, 2}, about({1, 1, 1}, 120)}) {
        set(thing, "door", "hinge", four(same));
        CHECK_FALSE(entry(entries(world, thing), "hinge").set);
    }

    // No rotation at all is a change for this one.
    set(thing, "door", "hinge", four({0, 0, 0, 1}));
    CHECK(entry(entries(world, thing), "hinge").set);
}


TEST_CASE_FIXTURE(Scene, "lumens carries its unit and says whether it has been set") {
    Id lamp = with({"light"});

    Entry lumens = entry(entries(world, lamp), "lumens");
    CHECK(lumens.label == "Lumens");
    CHECK(lumens.unit == "lm");
    CHECK(lumens.value == Json(800.0));
    CHECK_FALSE(lumens.set);

    set(lamp, "light", "lumens", 900.0);
    CHECK(entry(entries(world, lamp), "lumens").set);

    set(lamp, "light", "lumens", 800.0);
    CHECK_FALSE(entry(entries(world, lamp), "lumens").set);
}


TEST_CASE_FIXTURE(Scene, "a changed colour, choice or model is set until it's put back") {
    Id thing = with({"light", "mesh"});
    Json white = entry(entries(world, thing), "colour").value;

    set(thing, "light", "colour", Json::List{1.0, 0.5, 1.0});
    set(thing, "light", "kind", "sun");
    set(thing, "mesh", "model", "a_4n8t1v6w2y5z");

    auto changed = entries(world, thing);
    CHECK(entry(changed, "colour").set);
    CHECK(entry(changed, "kind").set);
    CHECK(entry(changed, "model").set);
    CHECK(entry(changed, "model").value == Json("a_4n8t1v6w2y5z"));

    set(thing, "light", "colour", white);
    set(thing, "light", "kind", "point");
    set(thing, "mesh", "model", Json());

    auto restored = entries(world, thing);
    CHECK_FALSE(entry(restored, "colour").set);
    CHECK_FALSE(entry(restored, "kind").set);
    CHECK_FALSE(entry(restored, "model").set);
    CHECK(entry(restored, "model").value.isNull());
}


TEST_CASE_FIXTURE(Scene, "an object with no components has no rows and can be given any") {
    Id thing = with({});

    CHECK(entries(world, thing).empty());

    Names every{"camera", "door", "light", "mesh", "transform", "trapDoor"};
    CHECK(addable(world, thing, "") == every);
}


TEST_CASE_FIXTURE(Scene, "an object that's gone gives nothing") {
    Id thing = with({"light"});
    world.destroy(thing);

    CHECK(entries(world, thing).empty());
    CHECK(addable(world, thing, "").empty());
    CHECK(entries(world, Id{}).empty());
    CHECK(addable(world, Id{}, "").empty());
}


TEST_CASE_FIXTURE(Scene, "an object with a light can't be offered another") {
    Id lamp = with({"light"});

    CHECK(addable(world, lamp, "") == Names{"camera", "door", "mesh", "transform", "trapDoor"});
}


TEST_CASE_FIXTURE(Scene, "names that start with what was typed are offered first") {
    Id thing = with({});

    // Camera and transform hold an m, and camera comes before mesh by name.
    CHECK(addable(world, thing, "m") == Names{"mesh", "camera", "transform"});
    CHECK(addable(world, thing, "M") == Names{"mesh", "camera", "transform"});
    CHECK(addable(world, thing, "a") == Names{"camera", "transform", "trapDoor"});
    CHECK(addable(world, thing, "TRAPD") == Names{"trapDoor"});
    CHECK(addable(world, thing, "zz").empty());
}


TEST_CASE_FIXTURE(Scene, "an object with every component is offered none") {
    Id thing = with({"camera", "door", "light", "mesh", "transform", "trapDoor"});

    CHECK(addable(world, thing, "").empty());
    CHECK(addable(world, thing, "m").empty());
}
