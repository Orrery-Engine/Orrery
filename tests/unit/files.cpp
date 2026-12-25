#include "project/files.h"
#include "describe/builtin.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using orrery::Id;
using orrery::Json;
using orrery::Record;

// The components the built-in ones don't cover: text, a reference, an integer and a true or false.
struct Sign {
    bool lit = false;
    int count = 0;
    std::string label;
    Id target;
};

static const char* lamp = "{\n"
                          "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                          "  \"light\": {\n"
                          "    \"colour\": [1.0, 0.72, 0.4]\n"
                          "  },\n"
                          "  \"name\": \"Lamp\",\n"
                          "  \"parent\": \"e_2b8d1x0c9k3m\",\n"
                          "  \"transform\": {\n"
                          "    \"position\": [1.2, 0.0, 2.1]\n"
                          "  },\n"
                          "  \"v\": 1\n"
                          "}\n";

struct Files {
    orrery::Schema schema;
    orrery::Migrations migrations;
    orrery::Random random{11};

    Files() {
        orrery::builtin(schema);
        schema.add<Sign>("sign", "",
                         {orrery::field("lit", &Sign::lit), orrery::field("count", &Sign::count), orrery::field("label", &Sign::label),
                          orrery::field("target", &Sign::target)});
    }

    Id fresh() { return Id::make(Id::Kind::object, random); }
    orrery::Result<Record> read(const std::string& text) { return orrery::readObject(text, schema, migrations); }

    // A file with the three keys every object has, and whatever else is asked for.
    orrery::Result<Record> with(const std::string& more) {
        return read("{\"id\": \"e_7f3k2m9q4d1x\", \"name\": \"Lamp\", \"v\": 1, " + more + "}");
    }
};

static Id parsed(const char* text) { return Id::parse(text).value(); }

template <class T> static void refused(const orrery::Result<T>& outcome, const std::string& code, const std::string& path) {
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == code);
    CHECK(outcome.error().path == path);
    CHECK_FALSE(outcome.error().detail.empty());
}

TEST_CASE_FIXTURE(Files, "an object writes only what differs from the defaults") {
    orrery::World world(schema);
    auto room = parsed("e_2b8d1x0c9k3m"), id = parsed("e_7f3k2m9q4d1x");
    world.create(room, "Room");
    world.create(id, "Lamp", room);
    world.add(id, "light");
    world.add(id, "transform");
    world.set(id, "light", "colour", orrery::parse("[1.0, 0.72, 0.4]").value());
    world.set(id, "transform", "position", orrery::parse("[1.2, 0.0, 2.1]").value());
    CHECK(orrery::writeObject(orrery::take(world, id, migrations).value()) == lamp);
}

TEST_CASE_FIXTURE(Files, "a component left at its defaults writes as an empty map") {
    Record record;
    record.id = parsed("e_7f3k2m9q4d1x");
    record.name = "Lamp";
    record.components["light"] = orrery::parse("{}").value();
    CHECK(orrery::writeObject(record) == "{\n  \"id\": \"e_7f3k2m9q4d1x\",\n  \"light\": {},\n  \"name\": \"Lamp\",\n  \"v\": 1\n}\n");
}

TEST_CASE_FIXTURE(Files, "a file edited by hand with CRLF reads the same and writes back canonical") {
    std::string windows = lamp;
    for (size_t at = 0; (at = windows.find('\n', at)) != std::string::npos; at += 2) windows.replace(at, 1, "\r\n");
    CHECK(orrery::writeObject(read(windows).value()) == lamp);
}

TEST_CASE_FIXTURE(Files, "a default written out by hand is dropped and whole numbers gain their point") {
    auto record = with(R"("light": {"colour": [1, 1, 1], "kind": "point", "lumens": 300}, "transform": {"scale": [1, 1, 1]})").value();
    CHECK(orrery::writeObject(record) == "{\n"
                                         "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                                         "  \"light\": {\n"
                                         "    \"lumens\": 300.0\n"
                                         "  },\n"
                                         "  \"name\": \"Lamp\",\n"
                                         "  \"transform\": {},\n"
                                         "  \"v\": 1\n"
                                         "}\n");
}

TEST_CASE_FIXTURE(Files, "an unknown component or field is refused with its path") {
    auto wings = read("{\"id\": \"e_7f3k2m9q4d1x\", \"name\": \"Lamp\", \"v\": 1, \"wings\": {}}");
    refused(wings, "unknown", "wings");
    auto mass = read("{\"id\": \"e_7f3k2m9q4d1x\", \"light\": {\"mass\": 2}, \"name\": \"Lamp\", \"v\": 1}");
    refused(mass, "unknown", "light.mass");
}

TEST_CASE_FIXTURE(Files, "a value its field won't take is refused with the component in front") {
    refused(with(R"("light": {"lumens": -1})"), "range", "light.lumens");
    refused(with(R"("light": {"lumens": "bright"})"), "mismatch", "light.lumens");
    refused(with(R"("sign": {"target": "lamp"})"), "invalid", "sign.target");
}

TEST_CASE_FIXTURE(Files, "text that isn't JSON is refused with its line") {
    auto broken = read("{\n<<<<<<< HEAD\n}\n");
    refused(broken, "invalid", "");
    CHECK(broken.error().detail.starts_with("line 2: "));
}

TEST_CASE_FIXTURE(Files, "the wrong kind of value is a mismatch") {
    refused(read("[1]"), "mismatch", "");
    refused(with(R"("light": 5)"), "mismatch", "light");
    refused(read(R"({"id": "e_7f3k2m9q4d1x", "name": 5, "v": 1})"), "mismatch", "name");
    refused(read(R"({"id": 5, "name": "Lamp", "v": 1})"), "mismatch", "id");
    refused(with(R"("parent": null)"), "mismatch", "parent");
    refused(with(R"("prefab": 5)"), "mismatch", "prefab");
    refused(read(R"({"id": "e_7f3k2m9q4d1x", "name": "Lamp", "v": 1.0})"), "mismatch", "v");
}

TEST_CASE_FIXTURE(Files, "a file without id, name or v is refused at the one that's missing") {
    refused(read(R"({"name": "Lamp", "v": 1})"), "invalid", "id");
    refused(read(R"({"id": "e_7f3k2m9q4d1x", "v": 1})"), "invalid", "name");
    refused(read(R"({"id": "e_7f3k2m9q4d1x", "name": "Lamp"})"), "invalid", "v");
}

TEST_CASE_FIXTURE(Files, "an ID of the wrong kind or shape is refused") {
    refused(read(R"({"id": "s_7f3k2m9q4d1x", "name": "Lamp", "v": 1})"), "invalid", "id");
    refused(with(R"("parent": "s_2b8d1x0c9k3m")"), "invalid", "parent");
    refused(with(R"("parent": "")"), "invalid", "parent");
    refused(with(R"("prefab": "s_2b8d1x0c9k3m")"), "invalid", "prefab");
    refused(with(R"("prefab": "e_2b8d1x0c9k3m")"), "invalid", "prefab");
}

TEST_CASE_FIXTURE(Files, "a file from a newer Orrery is refused and says so") {
    auto newer = read(R"({"id": "e_7f3k2m9q4d1x", "name": "Lamp", "v": 2, "wings": {}})");
    refused(newer, "invalid", "v");
    CHECK(newer.error().detail.find("newer Orrery") != std::string::npos);
}

TEST_CASE_FIXTURE(Files, "an old file is lifted in memory and the text is left alone") {
    migrations.add("object", 0, [](Json& file) {
        auto& light = file["light"];
        light["colour"] = light["color"];
        light.erase("color");
    });
    const std::string old = R"({"id": "e_7f3k2m9q4d1x", "light": {"color": [1, 0, 0]}, "name": "Lamp", "v": 0})";
    std::string text = old;

    auto record = read(text).value();
    CHECK(text == old);
    CHECK(record.version == 1);
    CHECK(orrery::write(record.components["light"]["colour"]) == "[1.0, 0.0, 0.0]\n");
    CHECK(orrery::writeObject(record) == "{\n"
                                         "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                                         "  \"light\": {\n"
                                         "    \"colour\": [1.0, 0.0, 0.0]\n"
                                         "  },\n"
                                         "  \"name\": \"Lamp\",\n"
                                         "  \"v\": 1\n"
                                         "}\n");
}

TEST_CASE_FIXTURE(Files, "a lifted record writes the version it was lifted to") {
    migrations.add("object", 1, [](Json&) {});
    CHECK(orrery::writeObject(with(R"("light": {})").value()) ==
          "{\n  \"id\": \"e_7f3k2m9q4d1x\",\n  \"light\": {},\n  \"name\": \"Lamp\",\n  \"v\": 2\n}\n");
}

TEST_CASE_FIXTURE(Files, "an object taken from a world isn't migrated again when it's read back") {
    migrations.add("object", 1, [](Json& file) { file["name"] = file["name"].asText() + " (moved)"; });
    orrery::World world(schema);
    auto id = fresh();
    world.create(id, "Lamp");

    auto record = orrery::take(world, id, migrations).value();
    CHECK(record.version == 2);
    CHECK(read(orrery::writeObject(record)).value().name == "Lamp");
}

TEST_CASE("every step from the file's version runs once and in order") {
    orrery::Migrations migrations;
    CHECK(migrations.latest("object") == 1);
    // Neither step touches v.
    migrations.add("object", 2, [](Json& file) { file["steps"] = file["steps"].asText() + "b"; });
    migrations.add("object", 1, [](Json& file) { file["steps"] = "a"; });
    migrations.add("scene", 7, [](Json&) {});
    CHECK(migrations.latest("object") == 3);
    CHECK(migrations.latest("scene") == 8);

    auto file = orrery::parse(R"({"v": 1})").value();
    REQUIRE(migrations.lift("object", file).ok());
    CHECK(orrery::write(file) == "{\n  \"steps\": \"ab\",\n  \"v\": 3\n}\n");
}

TEST_CASE("a version with no step to lift it is refused at v") {
    orrery::Migrations migrations;
    migrations.add("object", 2, [](Json&) {});
    for (auto text : {R"({"v": 1})", R"({"v": -9223372036854775808})"}) {
        auto file = orrery::parse(text).value();
        auto lifted = migrations.lift("object", file);
        refused(lifted, "invalid", "v");
        CHECK(lifted.error().detail.find("Check its v") != std::string::npos);
    }
    auto unregistered = orrery::parse(R"({"v": 0})").value();
    refused(migrations.lift("scene", unregistered), "invalid", "v");
}

TEST_CASE("registering the same step twice throws") {
    orrery::Migrations migrations;
    migrations.add("object", 0, [](Json&) {});
    CHECK_THROWS_AS(migrations.add("object", 0, [](Json&) {}), std::logic_error);
    CHECK_NOTHROW(migrations.add("scene", 0, [](Json&) {}));
}

TEST_CASE_FIXTURE(Files, "a step that meets the wrong kind of value refuses the file") {
    migrations.add("object", 0, [](Json& file) { file["light"]["colour"] = 1; });
    refused(read(R"({"id": "e_7f3k2m9q4d1x", "light": 5, "name": "Lamp", "v": 0})"), "invalid", "v");
}

TEST_CASE_FIXTURE(Files, "a number a step leaves that isn't finite is refused") {
    migrations.add("object", 0, [](Json& file) { file["light"]["lumens"] = std::numeric_limits<double>::infinity(); });
    refused(read(R"({"id": "e_7f3k2m9q4d1x", "name": "Lamp", "v": 0})"), "invalid", "light.lumens");
}

TEST_CASE_FIXTURE(Files, "overrides are checked and keep values that equal the default") {
    auto record = with(R"("prefab": "p_4n8t1v6w2y5z", "overrides": {"e_3c5g7j9m1p2r": {"light": {"lumens": 800}}})").value();
    CHECK(record.prefab == parsed("p_4n8t1v6w2y5z"));
    CHECK(orrery::writeObject(record) == "{\n"
                                         "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                                         "  \"name\": \"Lamp\",\n"
                                         "  \"overrides\": {\n"
                                         "    \"e_3c5g7j9m1p2r\": {\n"
                                         "      \"light\": {\n"
                                         "        \"lumens\": 800.0\n"
                                         "      }\n"
                                         "    }\n"
                                         "  },\n"
                                         "  \"prefab\": \"p_4n8t1v6w2y5z\",\n"
                                         "  \"v\": 1\n"
                                         "}\n");
}

TEST_CASE_FIXTURE(Files, "a prefab with nothing overridden writes no overrides") {
    auto record = with(R"("prefab": "p_4n8t1v6w2y5z", "overrides": {})").value();
    CHECK(orrery::writeObject(record) == "{\n"
                                         "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                                         "  \"name\": \"Lamp\",\n"
                                         "  \"prefab\": \"p_4n8t1v6w2y5z\",\n"
                                         "  \"v\": 1\n"
                                         "}\n");
}

TEST_CASE_FIXTURE(Files, "a mistake in overrides is refused with its whole path") {
    auto overriding = [&](const std::string& overrides) { return with("\"prefab\": \"p_4n8t1v6w2y5z\", \"overrides\": " + overrides); };
    refused(with(R"("overrides": {})"), "invalid", "overrides");
    refused(overriding("5"), "mismatch", "overrides");
    refused(overriding(R"({"s_3c5g7j9m1p2r": {}})"), "invalid", "overrides.s_3c5g7j9m1p2r");
    refused(overriding(R"({"e_3c5g7j9m1p2r": 5})"), "mismatch", "overrides.e_3c5g7j9m1p2r");
    refused(overriding(R"({"e_3c5g7j9m1p2r": {"wings": {}}})"), "unknown", "overrides.e_3c5g7j9m1p2r.wings");
    refused(overriding(R"({"e_3c5g7j9m1p2r": {"light": 5}})"), "mismatch", "overrides.e_3c5g7j9m1p2r.light");
    refused(overriding(R"({"e_3c5g7j9m1p2r": {"light": {"mass": 1}}})"), "unknown", "overrides.e_3c5g7j9m1p2r.light.mass");
    refused(overriding(R"({"e_3c5g7j9m1p2r": {"light": {"lumens": -1}}})"), "range", "overrides.e_3c5g7j9m1p2r.light.lumens");
}

TEST_CASE_FIXTURE(Files, "an object at the top writes no parent, and names in any script keep their bytes") {
    orrery::World world(schema);
    auto id = parsed("e_7f3k2m9q4d1x");
    world.create(id, "Lámpara 灯 🕯");
    world.add(id, "sign");
    world.set(id, "sign", "label", "مصباح \"A\"\n");
    const std::string written = "{\n"
                                "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                                "  \"name\": \"Lámpara 灯 🕯\",\n"
                                "  \"sign\": {\n"
                                "    \"label\": \"مصباح \\\"A\\\"\\n\"\n"
                                "  },\n"
                                "  \"v\": 1\n"
                                "}\n";
    CHECK(orrery::writeObject(orrery::take(world, id, migrations).value()) == written);
    CHECK(orrery::writeObject(read(written).value()) == written);
}

TEST_CASE_FIXTURE(Files, "taking an object that isn't there is refused at id") {
    orrery::World world(schema);
    auto nobody = fresh();
    auto taken = orrery::take(world, nobody, migrations);
    refused(taken, "notFound", "id");
    CHECK(taken.error().got == nobody.text());
}

TEST_CASE_FIXTURE(Files, "taking what a file can't carry is refused with the field's path") {
    orrery::World world(schema);
    auto id = fresh();
    world.create(id, "Lamp");
    world.add(id, "light");
    world.add(id, "transform");
    world.add(id, "sign");
    REQUIRE(orrery::take(world, id, migrations).ok());

    constexpr double nan = std::numeric_limits<double>::quiet_NaN(), infinity = std::numeric_limits<double>::infinity();
    auto spoiled = [&](auto&& spoil, const std::string& path) {
        CAPTURE(path);
        auto light = *world.edit<orrery::Light>(id);
        auto transform = *world.edit<orrery::Transform>(id);
        auto sign = *world.edit<Sign>(id);
        spoil();
        refused(orrery::take(world, id, migrations), "invalid", path);
        *world.edit<orrery::Light>(id) = light;
        *world.edit<orrery::Transform>(id) = transform;
        *world.edit<Sign>(id) = sign;
    };
    spoiled([&] { world.edit<orrery::Light>(id)->lumens = nan; }, "light.lumens");
    spoiled([&] { world.edit<orrery::Light>(id)->lumens = infinity; }, "light.lumens");
    spoiled([&] { world.edit<orrery::Light>(id)->lumens = -1; }, "light.lumens");
    spoiled([&] { world.edit<orrery::Light>(id)->kind = 7; }, "light.kind");
    spoiled([&] { world.edit<orrery::Transform>(id)->position[1] = nan; }, "transform.position");
    spoiled([&] { world.edit<orrery::Transform>(id)->scale[2] = -infinity; }, "transform.scale");
    spoiled([&] { world.edit<Sign>(id)->label = "\xC3"; }, "sign.label");
    // Half of a surrogate pair, which UTF-8 has no place for.
    spoiled([&] { world.edit<Sign>(id)->label = "\xED\xA0\x80"; }, "sign.label");
    spoiled([&] { world.edit<Sign>(id)->target.bits = ~uint64_t{0}; }, "sign.target");

    world.rename(id, "\xC3");
    refused(orrery::take(world, id, migrations), "invalid", "name");
}

TEST_CASE_FIXTURE(Files, "taking an object or a parent with another kind of ID is refused") {
    orrery::World world(schema);
    auto scene = Id::make(Id::Kind::scene, random), id = fresh();
    world.create(scene, "Hall");
    world.create(id, "Lamp", scene);
    refused(orrery::take(world, scene, migrations), "invalid", "id");
    refused(orrery::take(world, id, migrations), "invalid", "parent");
}

static Record bare(Id id, Id parent = {}) {
    Record record;
    record.id = id;
    record.name = "Thing";
    record.parent = parent;
    return record;
}

static std::vector<Id> ids(const std::vector<Record>& records) {
    std::vector<Id> every;
    for (const auto& record : records) every.push_back(record.id);
    return every;
}

TEST_CASE("parents come first and loops come last, however the records arrive") {
    auto id = [](uint64_t number) { return Id{number}; };
    // 9 holds 5 and 3, and 5 holds 1. The parent of 2 and of 12 is not here, and 12 holds 11. 6 and 7 are each other's, and 4
    // hangs from that loop.
    std::vector<Record> records{bare(id(1), id(5)), bare(id(2), id(8)), bare(id(3), id(9)), bare(id(4), id(6)),   bare(id(5), id(9)),
                                bare(id(6), id(7)), bare(id(7), id(6)), bare(id(9)),        bare(id(11), id(12)), bare(id(12), id(8))};
    std::vector<Id> expected{id(9), id(3), id(5), id(1), id(2), id(12), id(11), id(4), id(6), id(7)};
    CHECK(ids(orrery::ordered(records)) == expected);
    std::ranges::reverse(records);
    CHECK(ids(orrery::ordered(records)) == expected);
}

TEST_CASE_FIXTURE(Files, "a subtree taken out of a world can be put back under its old parent") {
    orrery::World world(schema);
    // Each child has a lower ID than its parent, so ID order alone would put the child first.
    Id room{9}, shelf{3}, box{2}, coin{1};
    REQUIRE(world.create(room, "Room").ok());
    REQUIRE(world.create(shelf, "Shelf", room).ok());
    REQUIRE(world.create(box, "Box", shelf).ok());
    REQUIRE(world.create(coin, "Coin", box).ok());
    auto before = orrery::hash(world);

    std::vector<Record> taken;
    for (auto id : {coin, box, shelf}) taken.push_back(orrery::take(world, id, migrations).value());
    world.destroy(shelf);
    for (const auto& record : orrery::ordered(taken)) REQUIRE(orrery::put(world, record).ok());
    CHECK(orrery::hash(world) == before);
}

TEST_CASE("two records with one ID are both kept, in the same order either way round") {
    auto first = bare(Id{1}), second = bare(Id{1});
    second.name = "Other";
    auto one = orrery::ordered({first, second, bare(Id{2}, Id{1})});
    auto other = orrery::ordered({bare(Id{2}, Id{1}), second, first});
    REQUIRE(one.size() == 3);
    REQUIRE(other.size() == 3);
    for (size_t each = 0; each < 3; each++) CHECK(orrery::writeObject(one[each]) == orrery::writeObject(other[each]));
}

TEST_CASE("a chain far deeper than any stack is still put in order") {
    std::vector<Record> records;
    // The child has the lower ID, so sorting by ID alone would get every pair wrong.
    for (uint64_t each = 1; each < 200000; each++) records.push_back(bare(Id{each}, Id{each + 1}));
    records.push_back(bare(Id{200000}));
    auto sorted = orrery::ordered(std::move(records));
    REQUIRE(sorted.size() == 200000);
    CHECK(sorted.front().id == Id{200000});
    CHECK(sorted.back().id == Id{1});
}

TEST_CASE_FIXTURE(Files, "a record that can't be put leaves the world as it was") {
    orrery::World world(schema);
    auto room = fresh();
    world.create(room, "Room");
    auto before = orrery::hash(world);

    refused(orrery::put(world, bare(fresh(), fresh())), "notFound", "parent");

    auto component = bare(fresh(), room);
    component.components["light"] = orrery::parse(R"({"lumens": 5.0})").value();
    component.components["wings"] = Json::Map();
    refused(orrery::put(world, component), "unknown", "wings");

    auto field = bare(fresh(), room);
    field.components["light"] = orrery::parse(R"({"mass": 5.0})").value();
    refused(orrery::put(world, field), "unknown", "light.mass");

    refused(orrery::put(world, bare(room)), "taken", "id");
    CHECK(world.count() == 1);
    CHECK(orrery::hash(world) == before);
}

TEST_CASE_FIXTURE(Files, "an instance of a prefab is refused before the world is touched") {
    orrery::World world(schema);
    // The parent isn't there either, so an answer about prefab shows the world was never asked.
    auto instance = bare(fresh(), fresh());
    instance.prefab = Id::make(Id::Kind::prefab, random);
    refused(orrery::put(world, instance), "invalid", "prefab");

    instance.parent = {};
    refused(orrery::put(world, instance), "invalid", "prefab");
    CHECK(world.count() == 0);
}

// Every kind of value, often the default and often not.
struct Values {
    orrery::Random& random;

    uint32_t below(uint32_t limit) { return random.next() % limit; }

    double number() {
        constexpr double usual[] = {0.0, -0.0, 1.0, 800.0, 0.1, 1e-7, 1e21, -1e300, 5e-324};
        if (below(2)) return usual[below(9)];
        uint64_t high = random.next(), low = random.next();
        auto any = std::bit_cast<double>(high << 32 | low);
        return std::isfinite(any) ? any : 2.5;
    }

    Json numbers(int length) {
        Json::List list;
        for (int each = 0; each < length; each++) list.push_back(number());
        return list;
    }

    std::string text() {
        const char* pieces[] = {"a", " ", "\"", "\\", "\n", "\t", "\x01", "/", "é", "灯", "مصباح", "🕯"};
        std::string made;
        for (auto length = below(8); length; length--) made += pieces[below(12)];
        return made;
    }

    void fill(orrery::World& world, Id id) {
        if (below(2)) {
            world.add(id, "light");
            world.set(id, "light", "colour", numbers(3));
            world.set(id, "light", "kind", below(2) ? "point" : "sun");
            world.set(id, "light", "lumens", std::abs(number()));
        }
        if (below(2)) {
            world.add(id, "transform");
            world.set(id, "transform", "position", numbers(3));
            world.set(id, "transform", "rotation", numbers(4));
        }
        if (below(2)) {
            world.add(id, "sign");
            world.set(id, "sign", "lit", below(2) == 1);
            world.set(id, "sign", "count", static_cast<int>(random.next()));
            world.set(id, "sign", "label", text());
            if (below(2)) world.set(id, "sign", "target", Id::make(Id::Kind::object, random).text());
        }
    }
};

TEST_CASE_FIXTURE(Files, "writing, reading and writing again gives the same bytes") {
    Values values{random};
    for (int each = 0; each < 500; each++) {
        orrery::World world(schema);
        auto room = fresh(), id = fresh();
        world.create(room, "Room");
        world.create(id, values.text(), values.below(2) ? room : Id{});
        values.fill(world, id);
        auto record = orrery::take(world, id, migrations).value();
        if (values.below(2)) {
            record.prefab = Id::make(Id::Kind::prefab, random);
            Json lumens;
            lumens["light"]["lumens"] = std::abs(values.number());
            if (values.below(2)) record.overrides[fresh().text()] = lumens;
        }

        auto written = orrery::writeObject(record);
        CAPTURE(written);
        auto back = read(written);
        REQUIRE(back.ok());
        CHECK(orrery::writeObject(back.value()) == written);
    }
}

TEST_CASE_FIXTURE(Files, "a world saved to records and loaded again hashes the same") {
    Values values{random};
    orrery::World first(schema), second(schema);
    std::vector<Id> made;
    for (int each = 0; each < 100; each++) {
        auto id = fresh();
        auto parent = made.empty() || values.below(4) == 0 ? Id{} : made[values.below(static_cast<uint32_t>(made.size()))];
        REQUIRE(first.create(id, values.text(), parent).ok());
        values.fill(first, id);
        made.push_back(id);
    }

    std::vector<Record> records;
    for (auto id : first.all()) records.push_back(read(orrery::writeObject(orrery::take(first, id, migrations).value())).value());
    std::ranges::reverse(records);
    for (const auto& record : orrery::ordered(std::move(records))) REQUIRE(orrery::put(second, record).ok());

    CHECK(second.count() == 100);
    CHECK(orrery::hash(first) == orrery::hash(second));
}

// Where each fault is, in the order they come.
static std::vector<std::string> paths(const orrery::Reading& reading) {
    std::vector<std::string> found;
    for (const auto& fault : reading.faults) found.push_back(fault.path);
    return found;
}

TEST_CASE_FIXTURE(Files, "every bad value in a file is found, and readObject gives the first") {
    auto text = R"({"id": "e_7f3k2m9q4d1x", "light": {"lumens": -1, "mass": 2}, "name": 5, "parent": "lamp", "v": 1, "wings": {}})";
    auto reading = orrery::examine(text, schema, migrations);
    CHECK(paths(reading) == std::vector<std::string>{"name", "parent", "light.lumens", "light.mass", "wings"});
    CHECK(reading.faults[2].code == "range");
    CHECK(reading.record.id == parsed("e_7f3k2m9q4d1x"));
    refused(read(text), "mismatch", "name");
}

TEST_CASE_FIXTURE(Files, "a file with no ID or name is told both before anything about its values") {
    auto reading = orrery::examine(R"({"parent": "lamp", "v": 1})", schema, migrations);
    CHECK(paths(reading) == std::vector<std::string>{"id", "name", "parent"});
}

TEST_CASE_FIXTURE(Files, "a bad parent leaves the ID, and a good parent survives a bad ID") {
    auto reading = orrery::examine(R"({"id": "lamp", "name": "Lamp", "parent": "e_2b8d1x0c9k3m", "v": 1})", schema, migrations);
    CHECK(paths(reading) == std::vector<std::string>{"id"});
    CHECK(reading.record.parent == parsed("e_2b8d1x0c9k3m"));
}

TEST_CASE_FIXTURE(Files, "every bad override is found") {
    auto head = std::string(R"({"id": "e_7f3k2m9q4d1x", "name": "Lamp", "v": 1, )");
    auto overrides = R"("overrides": {"e_2b8d1x0c9k3m": {"light": {"lumens": -1}}, "lamp": {"wings": {}}}})";
    std::vector<std::string> inside{"overrides.e_2b8d1x0c9k3m.light.lumens", "overrides.lamp", "overrides.lamp.wings"};

    auto without = orrery::examine(head + overrides, schema, migrations);
    auto want = inside;
    want.insert(want.begin(), "overrides");
    CHECK(paths(without) == want);

    // A prefab that is there and wrong is one fault, and is not also reported as missing.
    auto wrong = orrery::examine(head + R"("prefab": "lamp", )" + overrides, schema, migrations);
    want.front() = "prefab";
    CHECK(paths(wrong) == want);
}


TEST_CASE_FIXTURE(Files, "objects from a read go in parents first, whatever order their IDs sort in") {
    orrery::World world(schema);
    // The lamp's ID sorts ahead of the room it's in.
    auto objects = orrery::parse(R"({
        "e_2b8d1x0c9k3m": {"name": "Lamp", "parent": "e_7f3k2m9q4d1x",
                           "light": {"lumens": 450.0}, "v": 1},
        "e_7f3k2m9q4d1x": {"name": "Room", "v": 1}
    })")
                       .value();
    REQUIRE(orrery::fill(world, objects, migrations).ok());
    auto lit = parsed("e_2b8d1x0c9k3m");
    CHECK(world.count() == 2);
    CHECK(world.parent(lit) == parsed("e_7f3k2m9q4d1x"));
    CHECK(world.get(lit, "light", "lumens").value() == Json(450.0));
}

TEST_CASE_FIXTURE(Files, "a read that holds something wrong is refused and says which object") {
    orrery::World world(schema);
    auto filled = [&](const char* objects) { return orrery::fill(world, orrery::parse(objects).value(), migrations); };

    SUBCASE("a bad ID") { refused(filled(R"({"lamp": {"name": "Lamp", "v": 1}})"), "invalid", "objects.lamp.id"); }
    SUBCASE("a parent that isn't there") {
        auto orphan = R"({"e_7f3k2m9q4d1x": {"name": "Lamp", "parent": "e_2b8d1x0c9k3m", "v": 1}})";
        refused(filled(orphan), "notFound", "objects.e_7f3k2m9q4d1x.parent");
    }
    SUBCASE("a wrong value") {
        auto bright = R"({"e_7f3k2m9q4d1x": {"name": "Lamp", "light": {"lumens": "x"}, "v": 1}})";
        refused(filled(bright), "mismatch", "objects.e_7f3k2m9q4d1x.light.lumens");
    }
    SUBCASE("an object that isn't a map") { refused(filled(R"({"e_7f3k2m9q4d1x": 3})"), "mismatch", "objects.e_7f3k2m9q4d1x"); }
    SUBCASE("objects that aren't a map") { refused(filled("[]"), "mismatch", "objects"); }
}


// What writeObject gave for the object below before plain was laid out from a copy.
static const char* awkwardFile = "{\n"
                                 "  \"camera\": {},\n"
                                 "  \"id\": \"e_7f3k2m9q4d1x\",\n"
                                 "  \"light\": {\n"
                                 "    \"lumens\": 450.5\n"
                                 "  },\n"
                                 "  \"mesh\": {\n"
                                 "    \"model\": \"a_7f3k2m9q4d1x\"\n"
                                 "  },\n"
                                 "  \"name\": \"The \\\"last\\\" lamp, Caf\xC3\xA9 \xE7\x81\xAF\",\n"
                                 "  \"parent\": \"e_2b8d1x0c9k3m\",\n"
                                 "  \"sign\": {\n"
                                 "    \"label\": \"Mind the \\\"step\\\"\\n\xC3\xBC\"\n"
                                 "  },\n"
                                 "  \"transform\": {},\n"
                                 "  \"v\": 1\n"
                                 "}\n";

TEST_CASE_FIXTURE(Files, "an object's awkward values are written in the bytes they always were") {
    orrery::World world(schema);
    auto room = parsed("e_2b8d1x0c9k3m"), id = parsed("e_7f3k2m9q4d1x");
    world.create(room, "Room");
    world.create(id, "The \"last\" lamp, Caf\xC3\xA9 \xE7\x81\xAF", room);

    world.add(id, "camera");
    world.add(id, "light");
    world.add(id, "mesh");
    world.add(id, "sign");
    world.add(id, "transform");
    world.set(id, "light", "lumens", Json(450.5));
    world.set(id, "mesh", "model", Json("a_7f3k2m9q4d1x"));
    world.set(id, "sign", "label", Json("Mind the \"step\"\n\xC3\xBC"));

    CHECK(orrery::writeObject(orrery::plain(world, id, migrations).value()) == awkwardFile);

    const auto copy = world.copy(id);
    world.destroy(room);
    CHECK(orrery::writeObject(orrery::plain(copy, schema, migrations).value()) == awkwardFile);
}
