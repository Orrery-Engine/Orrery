#include "describe/describe.h"
#include "describe/builtin.h"
#include "project/files.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using orrery::Field;
using orrery::Id;
using orrery::Json;

TEST_CASE("a vector of the right length is accepted and made of doubles") {
    orrery::Schema schema;
    orrery::builtin(schema);
    auto position = schema.find("transform")->field("position");
    CHECK(orrery::write(orrery::check(*position, orrery::parse("[1, 0, 2.5]").value()).value()) == "[1.0, 0.0, 2.5]\n");
    CHECK(orrery::check(*position, orrery::parse("[1, 2]").value()).error().code == "mismatch");
    CHECK(orrery::check(*position, orrery::parse("\"here\"").value()).error().code == "mismatch");
}
TEST_CASE("a value outside a field's range is refused") {
    orrery::Schema schema;
    orrery::builtin(schema);
    auto lumens = schema.find("light")->field("lumens");
    auto dark = orrery::check(*lumens, orrery::Json(-1));
    CHECK(dark.error().code == "range");
    CHECK(dark.error().want == "at least 0.0");
}
TEST_CASE("a choice outside the list is refused and the list is given") {
    orrery::Schema schema;
    orrery::builtin(schema);
    auto kind = schema.find("light")->field("kind");
    auto laser = orrery::check(*kind, orrery::Json("laser"));
    CHECK(laser.error().code == "mismatch");
    CHECK(laser.error().want == "point, spot or sun");
}
TEST_CASE("a description lists every field with its kind and default") {
    orrery::Schema schema;
    orrery::builtin(schema);
    CHECK(orrery::write(orrery::describe(*schema.find("light"))) == "{\n"
                                                                    "  \"fields\": {\n"
                                                                    "    \"colour\": {\n"
                                                                    "      \"default\": [1.0, 1.0, 1.0],\n"
                                                                    "      \"kind\": \"colour\"\n"
                                                                    "    },\n"
                                                                    "    \"cone\": {\n"
                                                                    "      \"default\": 45.0,\n"
                                                                    "      \"kind\": \"number\",\n"
                                                                    "      \"least\": 1.0,\n"
                                                                    "      \"most\": 179.0,\n"
                                                                    "      \"unit\": \"degrees\"\n"
                                                                    "    },\n"
                                                                    "    \"kind\": {\n"
                                                                    "      \"choices\": [\n"
                                                                    "        \"point\",\n"
                                                                    "        \"spot\",\n"
                                                                    "        \"sun\"\n"
                                                                    "      ],\n"
                                                                    "      \"default\": \"point\",\n"
                                                                    "      \"kind\": \"choice\"\n"
                                                                    "    },\n"
                                                                    "    \"lumens\": {\n"
                                                                    "      \"default\": 800.0,\n"
                                                                    "      \"kind\": \"number\",\n"
                                                                    "      \"least\": 0.0,\n"
                                                                    "      \"unit\": \"lm\"\n"
                                                                    "    },\n"
                                                                    "    \"lux\": {\n"
                                                                    "      \"default\": 10000.0,\n"
                                                                    "      \"kind\": \"number\",\n"
                                                                    "      \"least\": 0.0,\n"
                                                                    "      \"unit\": \"lux\"\n"
                                                                    "    }\n"
                                                                    "  },\n"
                                                                    "  \"name\": \"light\",\n"
                                                                    "  \"v\": 1\n"
                                                                    "}\n");
}
TEST_CASE("a component can't take a name an object already uses") {
    orrery::Schema schema;
    struct Empty {};
    for (auto name : {"id", "name", "parent", "prefab", "overrides", "v", "notices"}) CHECK_THROWS(schema.add<Empty>(name, "", {}));
}

// The kinds that transform and light don't use.
struct Probe {
    bool on = true;
    int count = 3;
    int64_t total = 5;
    double ratio = 0.5;
    std::string label = "lamp";
    double corner[2]{1, 2};
    double tint[4]{0, 0, 0, 1};
    orrery::Id target;
};

// As many different types as a test needs, since a type can be registered only once.
template <int number> struct Filler {
    int count = 0;
};

template <int... numbers> void fill(orrery::Schema& schema, std::integer_sequence<int, numbers...>) {
    (schema.add<Filler<numbers>>("filler" + std::to_string(numbers), "", {}), ...);
}

static std::vector<Field> probeFields() {
    return {orrery::field("on", &Probe::on),       orrery::field("count", &Probe::count),  orrery::field("total", &Probe::total),
            orrery::field("ratio", &Probe::ratio), orrery::field("label", &Probe::label),  orrery::field("corner", &Probe::corner),
            orrery::field("tint", &Probe::tint),   orrery::field("target", &Probe::target)};
}

static orrery::Schema everything() {
    orrery::Schema schema;
    orrery::builtin(schema);
    schema.add<Probe>("probe", "", probeFields());
    return schema;
}

// Checks a value written as JSON and gives back the refusal.
static orrery::Error refusal(const Field& field, const char* given) {
    CAPTURE(given);
    auto checked = orrery::check(field, orrery::parse(given).value());
    REQUIRE_FALSE(checked.ok());
    return checked.error();
}

static bool accepted(const Field& field, const char* given) { return orrery::check(field, orrery::parse(given).value()).ok(); }

TEST_CASE("each field gets its kind from its member or from what was set") {
    auto schema = everything();
    auto kind = [&](const char* component, const char* field) { return schema.find(component)->field(field)->kind; };
    CHECK(kind("probe", "on") == Field::Kind::boolean);
    CHECK(kind("probe", "count") == Field::Kind::integer);
    CHECK(kind("probe", "total") == Field::Kind::integer);
    CHECK(kind("probe", "ratio") == Field::Kind::number);
    CHECK(kind("probe", "label") == Field::Kind::text);
    CHECK(kind("probe", "corner") == Field::Kind::vec2);
    CHECK(kind("transform", "position") == Field::Kind::vec3);
    CHECK(kind("probe", "tint") == Field::Kind::vec4);
    CHECK(kind("transform", "rotation") == Field::Kind::quat);
    CHECK(kind("light", "colour") == Field::Kind::colour);
    CHECK(kind("probe", "target") == Field::Kind::ref);
    CHECK(kind("light", "kind") == Field::Kind::choice);
}

TEST_CASE("every field's default is what a new component holds") {
    auto schema = everything();
    for (auto component : schema.all()) {
        for (const auto& field : component->fields) {
            CAPTURE(field.name);
            auto checked = orrery::check(field, field.fallback);
            REQUIRE(checked.ok());
            CHECK(checked.value() == field.fallback);
        }
    }
    auto probe = schema.find("probe");
    CHECK(probe->field("on")->fallback == Json(true));
    CHECK(probe->field("count")->fallback == Json(3));
    CHECK(probe->field("total")->fallback == Json(5));
    CHECK(probe->field("ratio")->fallback == Json(0.5));
    CHECK(probe->field("label")->fallback == Json("lamp"));
    CHECK(probe->field("corner")->fallback == Json(Json::List{1.0, 2.0}));
    CHECK(probe->field("target")->fallback == Json());
}

TEST_CASE("a checked value written into a component reads back the same") {
    auto schema = everything();
    Probe probe;
    auto set = [&](const char* name, const char* given) {
        CAPTURE(name);
        auto field = schema.find("probe")->field(name);
        auto value = orrery::check(*field, orrery::parse(given).value()).value();
        field->write(&probe, value);
        CHECK(field->read(&probe) == value);
    };
    set("on", "false");
    set("count", "-7");
    set("total", "9223372036854775807");
    set("ratio", "4");
    set("label", "\"door\"");
    set("corner", "[3, 4.5]");
    set("tint", "[1, 2, 3, 4]");
    set("target", "\"e_7f3k2m9q4d1x\"");

    CHECK_FALSE(probe.on);
    CHECK(probe.count == -7);
    CHECK(probe.total == std::numeric_limits<int64_t>::max());
    CHECK(probe.ratio == 4.0);
    CHECK(probe.label == "door");
    CHECK(probe.corner[1] == 4.5);
    CHECK(probe.tint[3] == 4.0);
    CHECK(probe.target.text() == "e_7f3k2m9q4d1x");

    set("target", "null");
    CHECK_FALSE(probe.target);
}

TEST_CASE("the built-in components write into their own structs") {
    auto schema = everything();
    orrery::Transform transform;
    auto rotation = schema.find("transform")->field("rotation");
    rotation->write(&transform, orrery::check(*rotation, orrery::parse("[1, 0, 0, 0]").value()).value());
    CHECK(transform.rotation[0] == 1.0);
    CHECK(transform.rotation[3] == 0.0);
    CHECK(transform.scale[0] == 1.0);

    orrery::Light light;
    auto colour = schema.find("light")->field("colour");
    colour->write(&light, orrery::check(*colour, orrery::parse("[1, 0.72, 0.4]").value()).value());
    CHECK(light.colour[1] == 0.72);
    CHECK(light.lumens == 800.0);
}

TEST_CASE("a choice is text outside the component and its place in the list inside") {
    auto schema = everything();
    auto kind = schema.find("light")->field("kind");
    orrery::Light light;
    CHECK(kind->fallback == Json("point"));
    CHECK(kind->read(&light) == Json("point"));
    kind->write(&light, orrery::check(*kind, Json("sun")).value());
    CHECK(light.kind == 2);
    CHECK(kind->read(&light) == Json("sun"));
    CHECK(refusal(*kind, "2").code == "mismatch");
    CHECK_FALSE(kind->least);
    CHECK_FALSE(kind->most);

    light.kind = 3;
    CHECK(kind->read(&light) == Json(3));
    light.kind = -1;
    CHECK(kind->read(&light) == Json(-1));
}

template <class Member> constexpr bool takesColour = requires(Member member) { orrery::colour("x", member); };
template <class Member> constexpr bool takesQuat = requires(Member member) { orrery::quat("x", member); };
template <class Member> constexpr bool takesChoice = requires(Member member) { orrery::choice("x", member, {"a"}); };

TEST_CASE("each field helper takes only the member its kind fits") {
    static_assert(takesColour<double (orrery::Light::*)[3]>);
    static_assert(!takesColour<double (Probe::*)[4]>);
    static_assert(takesQuat<double (Probe::*)[4]>);
    static_assert(!takesQuat<double (orrery::Light::*)[3]>);
    static_assert(takesChoice<int Probe::*>);
    static_assert(!takesChoice<int64_t Probe::*>);
    static_assert(!takesChoice<bool Probe::*>);
}

TEST_CASE("a choice whose default is outside its list is refused as it is made") {
    CHECK_THROWS_AS(orrery::choice("count", &Probe::count, {"one", "two"}), std::out_of_range);
}

TEST_CASE("a value on the edge of a range is accepted and one past it is refused") {
    auto field = orrery::field("ratio", &Probe::ratio);
    field.least = 1;
    field.most = 5;
    CHECK(accepted(field, "1"));
    CHECK(accepted(field, "5.0"));
    CHECK(refusal(field, "0.999999").want == "at least 1.0");
    CHECK(refusal(field, "5.000001").want == "at most 5.0");
    CHECK(refusal(field, "6").got == "6");
}

TEST_CASE("a vector's bounds apply to each of its numbers") {
    auto field = orrery::field("corner", &Probe::corner);
    field.least = 0;
    field.most = 1;
    CHECK(accepted(field, "[0, 1]"));
    CHECK(refusal(field, "[0.5, 2]").want == "at most 1.0");
    CHECK(refusal(field, "[-1, 0.5]").want == "at least 0.0");
    CHECK(refusal(field, "[0.5, 2]").got == "[0.5, 2]");
}

TEST_CASE("an int field refuses what an int can't hold") {
    auto field = orrery::field("count", &Probe::count);
    CHECK(accepted(field, "2147483647"));
    CHECK(accepted(field, "-2147483648"));
    CHECK(refusal(field, "2147483648").code == "range");
    CHECK(refusal(field, "2147483648").want == "at most 2147483647");
    CHECK(refusal(field, "-2147483649").want == "at least -2147483648");
}

TEST_CASE("an integer field takes no decimal point") {
    auto error = refusal(orrery::field("total", &Probe::total), "2.0");
    CHECK(error.code == "mismatch");
    CHECK(error.path == "total");
    CHECK(error.want == "an integer with no decimal point");
    CHECK(error.got == "2.0");
}

TEST_CASE("a value of the wrong kind is refused with what was wanted") {
    auto schema = everything();
    auto want = [&](const char* component, const char* name, const char* given) {
        auto error = refusal(*schema.find(component)->field(name), given);
        CHECK(error.code == "mismatch");
        CHECK(error.path == name);
        CHECK_FALSE(error.detail.empty());
        return error.want;
    };
    CHECK(want("probe", "on", "1") == "true or false");
    CHECK(want("probe", "count", "\"3\"") == "an integer with no decimal point");
    CHECK(want("probe", "ratio", "true") == "a number");
    CHECK(want("probe", "label", "null") == "text");
    CHECK(want("probe", "corner", "[1, 2, 3]") == "a list of 2 numbers");
    CHECK(want("transform", "position", "[1, \"2\", 3]") == "a list of 3 numbers");
    CHECK(want("probe", "tint", "{}") == "a list of 4 numbers");
    CHECK(want("transform", "rotation", "[0, 0, 1]") == "a list of 4 numbers");
    CHECK(want("light", "colour", "[1, 1, 1, 1]") == "a list of 3 numbers");
    CHECK(want("probe", "target", "7") == "an ID or null");
}

TEST_CASE("a ref takes null or an object's ID and says why text isn't one") {
    auto field = orrery::field("target", &Probe::target);
    CHECK(accepted(field, "null"));
    CHECK(accepted(field, "\"e_7f3k2m9q4d1x\""));
    auto error = refusal(field, "\"lamp\"");
    auto parsed = orrery::Id::parse("lamp").error();
    CHECK(error.path == "target");
    CHECK(error.code == parsed.code);
    CHECK(error.detail == parsed.detail);
    CHECK(error.want == parsed.want);
    CHECK(error.got == parsed.got);
    CHECK(refusal(field, "\"\"").code == "invalid");
}

TEST_CASE("transform is described as these bytes") {
    auto schema = everything();
    CHECK(orrery::write(orrery::describe(*schema.find("transform"))) == "{\n"
                                                                        "  \"fields\": {\n"
                                                                        "    \"position\": {\n"
                                                                        "      \"default\": [0.0, 0.0, 0.0],\n"
                                                                        "      \"kind\": \"vec3\",\n"
                                                                        "      \"unit\": \"m\"\n"
                                                                        "    },\n"
                                                                        "    \"rotation\": {\n"
                                                                        "      \"default\": [0.0, 0.0, 0.0, 1.0],\n"
                                                                        "      \"kind\": \"quat\",\n"
                                                                        "      \"unit\": \"degrees\"\n"
                                                                        "    },\n"
                                                                        "    \"scale\": {\n"
                                                                        "      \"default\": [1.0, 1.0, 1.0],\n"
                                                                        "      \"kind\": \"vec3\"\n"
                                                                        "    }\n"
                                                                        "  },\n"
                                                                        "  \"name\": \"transform\",\n"
                                                                        "  \"v\": 1\n"
                                                                        "}\n");
}

TEST_CASE("notes and integer bounds show up in a description") {
    orrery::Schema schema;
    auto count = orrery::field("count", &Probe::count);
    count.least = 0;
    count.most = 10;
    count.note = "How many are left.";
    schema.add<Probe>("probe", "Only for tests.", {count});
    CHECK(orrery::write(orrery::describe(*schema.find("probe"))) == "{\n"
                                                                    "  \"fields\": {\n"
                                                                    "    \"count\": {\n"
                                                                    "      \"default\": 3,\n"
                                                                    "      \"kind\": \"integer\",\n"
                                                                    "      \"least\": 0,\n"
                                                                    "      \"most\": 10,\n"
                                                                    "      \"note\": \"How many are left.\"\n"
                                                                    "    }\n"
                                                                    "  },\n"
                                                                    "  \"name\": \"probe\",\n"
                                                                    "  \"note\": \"Only for tests.\",\n"
                                                                    "  \"v\": 1\n"
                                                                    "}\n");
}

TEST_CASE("components and their fields are listed by name") {
    auto schema = everything();
    std::vector<std::string> names;
    for (auto component : schema.all()) names.push_back(component->name);
    CHECK(names == std::vector<std::string>{"camera", "light", "mesh", "probe", "transform"});
    CHECK(std::ranges::is_sorted(schema.find("probe")->fields, {}, &Field::name));
    CHECK(schema.find("probe")->size == sizeof(Probe));
    CHECK(schema.find("probe")->align == alignof(Probe));
    CHECK(schema.find("wings") == nullptr);
    CHECK(schema.find("probe")->field("wings") == nullptr);
}

TEST_CASE("a component found earlier is still there after more are added") {
    orrery::Schema schema;
    schema.add<Probe>("probe", "", probeFields());
    auto found = schema.find("probe");
    fill(schema, std::make_integer_sequence<int, 100>());
    CHECK(schema.find("probe") == found);
    CHECK(found->name == "probe");
}

TEST_CASE("a component or a field added twice is refused") {
    auto schema = everything();
    CHECK_THROWS_AS(schema.add<Probe>("probe", "", {}), std::logic_error);
    auto twice = orrery::field("count", &Probe::count);
    CHECK_THROWS_AS(schema.add<Filler<0>>("other", "", {twice, orrery::field("on", &Probe::on), twice}), std::logic_error);
    CHECK(schema.find("other") == nullptr);
}
TEST_CASE("a struct registered under a second name is refused") {
    auto schema = everything();
    CHECK_THROWS_AS(schema.add<Probe>("again", "", {}), std::logic_error);
    CHECK(schema.find("again") == nullptr);
    CHECK(schema.find(typeid(Probe)) == schema.find("probe"));
}

TEST_CASE("a ref holding a kind that doesn't exist reads as the bare number") {
    auto field = orrery::field("target", &Probe::target);
    Probe probe;
    probe.target.bits = uint64_t{4} << 60;
    CHECK(field.read(&probe) == Json(uint64_t{4} << 60));
}

TEST_CASE("a ref refuses an ID of another kind and says which it wants") {
    auto field = orrery::field("target", &Probe::target);
    auto want = [&](Id::Kind target, const char* given) {
        field.target = target;
        auto error = refusal(field, given);
        CHECK(error.code == "mismatch");
        CHECK(error.path == "target");
        return error.want;
    };
    CHECK(want(Id::Kind::object, "\"s_7f3k2m9q4d1x\"") == "an object's ID");
    CHECK(want(Id::Kind::scene, "\"p_7f3k2m9q4d1x\"") == "a scene's ID");
    CHECK(want(Id::Kind::prefab, "\"a_7f3k2m9q4d1x\"") == "a prefab's ID");
    CHECK(want(Id::Kind::asset, "\"e_7f3k2m9q4d1x\"") == "an asset's ID");
}

TEST_CASE("a mesh's model has to be an asset") {
    auto schema = everything();
    auto model = schema.find("mesh")->field("model");
    auto error = refusal(*model, "\"e_7f3k2m9q4d1x\"");
    CHECK(error.code == "mismatch");
    CHECK(error.want == "an asset's ID");
    CHECK(accepted(*model, "\"a_7f3k2m9q4d1x\""));
    CHECK(accepted(*model, "null"));
}

TEST_CASE("a description says what every kind of ref points at") {
    auto target = orrery::field("target", &Probe::target);
    std::vector<std::string> words;
    for (auto kind : {Id::Kind::object, Id::Kind::scene, Id::Kind::prefab, Id::Kind::asset}) {
        target.target = kind;
        orrery::Component probe{"probe", "", 1, 0, 0, {target}};
        words.push_back(orrery::describe(probe)["fields"]["target"]["target"].asText());
    }
    CHECK(words == std::vector<std::string>{"object", "scene", "prefab", "asset"});

    auto schema = everything();
    CHECK(orrery::describe(*schema.find("mesh"))["fields"]["model"]["target"] == Json("asset"));
}

TEST_CASE("a spot's cone outside 1 to 179 degrees is refused") {
    auto schema = everything();
    auto cone = schema.find("light")->field("cone");
    CHECK(refusal(*cone, "180").code == "range");
    CHECK(refusal(*cone, "180").want == "at most 179.0");
    CHECK(refusal(*cone, "0.5").want == "at least 1.0");
}

TEST_CASE("camera is described as these bytes") {
    auto schema = everything();
    CHECK(orrery::write(orrery::describe(*schema.find("camera"))) == "{\n"
                                                                     "  \"fields\": {\n"
                                                                     "    \"angle\": {\n"
                                                                     "      \"default\": 60.0,\n"
                                                                     "      \"kind\": \"number\",\n"
                                                                     "      \"least\": 1.0,\n"
                                                                     "      \"most\": 179.0,\n"
                                                                     "      \"unit\": \"degrees\"\n"
                                                                     "    },\n"
                                                                     "    \"exposure\": {\n"
                                                                     "      \"default\": 5.0,\n"
                                                                     "      \"kind\": \"number\",\n"
                                                                     "      \"least\": -10.0,\n"
                                                                     "      \"most\": 24.0,\n"
                                                                     "      \"unit\": \"EV\"\n"
                                                                     "    },\n"
                                                                     "    \"farthest\": {\n"
                                                                     "      \"default\": 1000.0,\n"
                                                                     "      \"kind\": \"number\",\n"
                                                                     "      \"least\": 0.01,\n"
                                                                     "      \"unit\": \"m\"\n"
                                                                     "    },\n"
                                                                     "    \"nearest\": {\n"
                                                                     "      \"default\": 0.1,\n"
                                                                     "      \"kind\": \"number\",\n"
                                                                     "      \"least\": 0.001,\n"
                                                                     "      \"unit\": \"m\"\n"
                                                                     "    }\n"
                                                                     "  },\n"
                                                                     "  \"name\": \"camera\",\n"
                                                                     "  \"v\": 1\n"
                                                                     "}\n");
}

TEST_CASE("the schema lists camera, light, mesh and transform") {
    orrery::Schema schema;
    orrery::builtin(schema);
    std::vector<std::string> names;
    for (auto component : schema.all()) names.push_back(component->name);
    CHECK(names == std::vector<std::string>{"camera", "light", "mesh", "transform"});
}

TEST_CASE("each field in the table shows its unit") {
    orrery::Schema schema;
    orrery::builtin(schema);
    std::map<std::string, std::string> units;
    for (auto component : schema.all()) {
        auto described = orrery::describe(*component);
        for (const auto& [name, field] : described["fields"].asMap())
            if (field.has("unit")) units[component->name + "." + name] = field["unit"].asText();
    }
    CHECK(units == std::map<std::string, std::string>{{"camera.angle", "degrees"},
                                                      {"camera.exposure", "EV"},
                                                      {"camera.farthest", "m"},
                                                      {"camera.nearest", "m"},
                                                      {"light.cone", "degrees"},
                                                      {"light.lumens", "lm"},
                                                      {"light.lux", "lux"},
                                                      {"transform.position", "m"},
                                                      {"transform.rotation", "degrees"}});
}

// The bytes of an object's file in the sample's one scene.
static std::string sampleFile(const char* object) {
    auto root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
    std::ifstream in(root / "samples" / "minimal" / "scenes" / "s_8xshnvnfwaxp" / "objects" / object, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Reads an object's file into the world and gives back the file that object is then written as.
static std::string rewritten(orrery::World& world, const std::string& file) {
    orrery::Migrations migrations;
    auto record = orrery::readObject(file, world.schema, migrations);
    REQUIRE(record.ok());
    REQUIRE(orrery::put(world, record.value()).ok());
    return orrery::writeObject(orrery::take(world, record.value().id, migrations).value());
}

TEST_CASE("a file written before lights had a cone still loads") {
    orrery::Schema schema;
    orrery::builtin(schema);
    orrery::World world(schema);
    auto room = sampleFile("e_jjm925ftyp4e.json"), lamp = sampleFile("e_kk91haf11gg0.json");
    REQUIRE_FALSE(lamp.empty());

    CHECK(rewritten(world, room) == room);
    CHECK(rewritten(world, lamp) == lamp);
    CHECK(world.get(Id::parse("e_kk91haf11gg0").value(), "light", "cone").value() == Json(45.0));
}

TEST_CASE("a mesh with no model is written back with no model line") {
    orrery::Schema schema;
    orrery::builtin(schema);
    orrery::World world(schema);
    std::string file = "{\n"
                       "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                       "  \"mesh\": {},\n"
                       "  \"name\": \"Crate\",\n"
                       "  \"v\": 1\n"
                       "}\n";
    CHECK(rewritten(world, file) == file);
}

TEST_CASE("a mesh's model is one line holding the asset's ID") {
    orrery::Schema schema;
    orrery::builtin(schema);
    orrery::World world(schema);
    std::string file = "{\n"
                       "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                       "  \"mesh\": {\n"
                       "    \"model\": \"a_3c9d1f7b2e5h\"\n"
                       "  },\n"
                       "  \"name\": \"Crate\",\n"
                       "  \"v\": 1\n"
                       "}\n";
    CHECK(rewritten(world, file) == file);
}
