#include "command/command.h"
#include "describe/builtin.h"
#include "world/pose.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using orrery::Id;
using orrery::Json;

namespace {

// Sorts after the built-in components, so it's the last one a create walks.
struct Zone {
    double radius = 1;
};

struct Sign {
    std::string label;
};

orrery::Schema withBuiltin() {
    orrery::Schema schema;
    orrery::builtin(schema);
    return schema;
}

std::string quoted(Id id) { return "\"" + id.text() + "\""; }

std::string idOnly(Id id) { return "{\"id\": " + quoted(id) + "}"; }

// value and expect are JSON text, and an empty expect leaves it out.
std::string params(Id id, const std::string& path, const std::string& value, const std::string& expect = "") {
    auto text = "{\"id\": " + quoted(id) + ", \"path\": \"" + path + "\", \"value\": " + value;
    if (!expect.empty()) text += ", \"expect\": " + expect;
    return text + "}";
}

std::string component(Id id, const std::string& name) { return "{\"id\": " + quoted(id) + ", \"component\": \"" + name + "\"}"; }

struct Desk {
    orrery::Schema schema;
    orrery::Random ids{3};
    orrery::World world;
    orrery::Migrations migrations;
    orrery::Prefabs prefabs;
    orrery::Commands commands;

    Desk() : schema(withBuiltin()), world(schema), commands(schema, migrations, prefabs) {}

    orrery::Result<orrery::Applied> run(const char* method, const std::string& text, const char* maker = "remy") {
        auto done = commands.apply(world, {method, orrery::parse(text).value(), maker}, ids);
        // As the hub does with one it has saved.
        if (done.ok() && done.value().prefab) prefabs.emplace(done.value().prefab->id, *done.value().prefab);
        return done;
    }

    // A lamp with a bulb in it, made into a prefab. The lamp is then an instance and the bulb its inner object.
    struct Lantern {
        Id lamp, bulb, inner;
        std::string prefab;
    };
    Lantern lantern(Id parent = {}) {
        auto top = lamp(parent);
        auto bulb = create("{\"name\": \"Bulb\", \"parent\": " + quoted(top) + ", \"components\": {\"light\": {\"lumens\": 40}}}");
        auto made = run("prefab.create", "{\"from\": " + quoted(top) + "}").value();
        return {top, orrery::derive(top, bulb), bulb, made.result["prefab"].asText()};
    }

    // Applies a command and then its inverse, which has to put the world back.
    void undone(const char* method, const std::string& text) {
        CAPTURE(method);
        CAPTURE(text);
        auto before = orrery::hash(world);
        auto done = run(method, text).value();
        CHECK(orrery::hash(world) != before);
        for (auto& undo : done.inverse) {
            auto back = commands.apply(world, undo, ids);
            CHECK_MESSAGE(back.ok(), undo.method, " ", orrery::write(undo.params));
        }
        CHECK(orrery::hash(world) == before);
    }

    Id create(const std::string& text) { return Id::parse(run("object.create", text).value().result["id"].asText()).value(); }

    Id make(const std::string& name, Id parent = {}) {
        auto under = parent ? ", \"parent\": " + quoted(parent) : "";
        return create("{\"name\": \"" + name + "\"" + under + "}");
    }

    Id lamp(Id parent = {}) {
        auto under = parent ? ", \"parent\": " + quoted(parent) : "";
        return create("{\"name\": \"Lamp\", \"components\": {\"light\": {}}" + under + "}");
    }

    // An object with a transform, which is JSON text for its fields.
    Id placed(const std::string& name, const std::string& transform, Id parent = {}) {
        auto under = parent ? ", \"parent\": " + quoted(parent) : "";
        return create("{\"name\": \"" + name + "\", \"components\": {\"transform\": " + transform + "}" + under + "}");
    }

    // The params that move an object under another, or to the top. transform is JSON text, and empty leaves it out.
    std::string moving(Id id, Id parent, const std::string& transform = "") {
        auto text = "{\"id\": " + quoted(id) + ", \"parent\": " + (parent ? quoted(parent) : "null");
        if (!transform.empty()) text += ", \"transform\": " + transform;
        return text + "}";
    }

    // One of each writing method. Under room go three objects whose IDs sort deepest first, so a delete's inverse has to
    // order them itself, and the deepest has a light away from its defaults.
    std::vector<std::pair<const char*, std::string>> cases(Id room, Id lit) {
        auto wing = Id::parse("e_zzzzzzzzzzzz").value(), shelf = Id::parse("e_mmmmmmmmmmmm").value();
        auto book = Id::parse("e_111111111111").value();
        create("{\"name\": \"Wing\", \"id\": " + quoted(wing) + ", \"parent\": " + quoted(room) + "}");
        create("{\"name\": \"Shelf\", \"id\": " + quoted(shelf) + ", \"parent\": " + quoted(wing) + "}");
        create("{\"name\": \"Book\", \"id\": " + quoted(book) + ", \"parent\": " + quoted(shelf) +
               ", \"components\": {\"light\": {\"colour\": [0.5, 0.25, 1], \"kind\": \"spot\", \"lumens\": 5}}}");

        return {
            {"object.set", params(lit, "light.lumens", "450")},
            {"object.set", params(lit, "name", "\"Lantern\"")},
            {"object.set", params(lit, "parent", quoted(shelf))},
            {"object.set", params(lit, "parent", "null")},
            {"object.move", moving(lit, shelf)},
            {"object.add", component(lit, "transform")},
            {"object.remove", component(book, "light")},
            {"object.create",
             "{\"name\": \"Desk\", \"parent\": " + quoted(room) + ", \"components\": {\"light\": {\"lumens\": 90}, \"transform\": {}}}"},
            {"object.delete", idOnly(room)},
        };
    }
};

} // namespace

TEST_CASE_FIXTURE(Desk, "creating an object with a light gives it an ID and its values") {
    auto made = run("object.create", R"({"name": "Lamp", "components": {"light": {"lumens": 450}}})").value();
    auto id = orrery::Id::parse(made.result["id"].asText()).value();
    CHECK(world.get(id, "light", "lumens").value() == orrery::Json(450.0));
    CHECK(made.saved == std::vector<orrery::Id>{id});
}

TEST_CASE_FIXTURE(Desk, "setting a value reports the one it replaced") {
    auto id = lamp();
    auto set = run("object.set", params(id, "light.lumens", "450")).value();
    CHECK(set.result["was"] == orrery::Json(800.0));
    CHECK(set.touched[0].path == "light.lumens");
}

TEST_CASE_FIXTURE(Desk, "a set that expected a different value is refused as stale and changes nothing") {
    auto id = lamp();
    auto before = orrery::hash(world);
    auto set = run("object.set", params(id, "light.lumens", "450", "100"));
    CHECK(set.error().code == "stale");
    CHECK(set.error().got == "800.0");
    CHECK(set.error().want == "100.0");
    CHECK(orrery::hash(world) == before);
}

TEST_CASE_FIXTURE(Desk, "a bad value is refused with the path and what was wanted") {
    auto id = lamp();
    CHECK(run("object.set", params(id, "light.lumens", "-1")).error().code == "range");
    CHECK(run("object.set", params(id, "light.mass", "2")).error().path == "light.mass");
    CHECK(run("object.set", params(id, "wings.span", "2")).error().code == "unknown");
}

TEST_CASE_FIXTURE(Desk, "a command for an object that was just deleted is refused and nothing is created") {
    auto id = lamp();
    run("object.delete", idOnly(id));
    auto late = run("object.set", params(id, "light.lumens", "450"));
    CHECK(late.error().code == "notFound");
    CHECK(world.count() == 0);
}

TEST_CASE_FIXTURE(Desk, "applying a command's inverse puts the world back") {
    auto room = make("Room"), id = lamp(room);
    for (auto [method, text] : cases(room, id)) {
        CAPTURE(method);
        CAPTURE(text);
        auto before = orrery::hash(world);
        auto done = commands.apply(world, {method, orrery::parse(text).value(), "remy"}, ids).value();
        CHECK(orrery::hash(world) != before);
        for (auto& undo : done.inverse) {
            auto undone = commands.apply(world, undo, ids);
            CHECK_MESSAGE(undone.ok(), undo.method, " ", orrery::write(undo.params));
        }
        CHECK(orrery::hash(world) == before);
    }
}

TEST_CASE_FIXTURE(Desk, "making a prefab leaves an instance in the original's place") {
    auto room = make("Room"), top = lamp(room), bulb = make("Bulb", top);
    auto done = run("prefab.create", "{\"from\": " + quoted(top) + "}").value();
    auto copy = orrery::derive(top, bulb);

    CHECK_FALSE(world.has(bulb));
    CHECK(world.name(copy) == "Bulb");
    CHECK(world.parent(copy) == top);
    CHECK(world.parent(top) == room);
    CHECK(world.inner(copy));
    REQUIRE(done.prefab);
    CHECK(done.result["prefab"] == Json(done.prefab->id.text()));
    CHECK(done.prefab->name == "Lamp");
    CHECK(done.prefab->root == top);
    CHECK_FALSE(done.prefab->objects.at(top).parent);
    CHECK(done.prefab->objects.at(bulb).parent == top);
    CHECK(done.saved == std::vector<Id>{top});
    CHECK(done.erased == std::vector<Id>{bulb});
    std::vector<Id> touched;
    for (const auto& touch : done.touched) touched.push_back(touch.object);
    std::ranges::sort(touched);
    std::vector<Id> every{top, bulb, copy};
    std::ranges::sort(every);
    CHECK(touched == every);
}

TEST_CASE_FIXTURE(Desk, "creating from a prefab places every object and saves only the instance") {
    auto first = lantern();
    auto done = run("object.create", "{\"name\": \"Second\", \"prefab\": \"" + first.prefab + "\"}").value();
    auto second = Id::parse(done.result["id"].asText()).value();
    auto bulb = orrery::derive(second, first.inner);
    CHECK(world.get(bulb, "light", "lumens").value() == Json(40.0));
    CHECK(done.saved == std::vector<Id>{second});
    REQUIRE(done.touched.size() == 2);
    CHECK(done.touched[0].object == second);
    CHECK(done.touched[1].object == bulb);
}

TEST_CASE_FIXTURE(Desk, "a set on an inner object saves the instance and touches the object") {
    auto made = lantern();
    auto done = run("object.set", params(made.bulb, "light.lumens", "300")).value();
    CHECK(done.saved == std::vector<Id>{made.lamp});
    REQUIRE(done.touched.size() == 1);
    CHECK(done.touched[0].object == made.bulb);
}

TEST_CASE_FIXTURE(Desk, "deleting an instance lists its inner objects and erases only its file") {
    auto made = lantern();
    auto done = run("object.delete", idOnly(made.lamp)).value();
    CHECK(done.result["deleted"].asList().size() == 2);
    CHECK(done.erased == std::vector<Id>{made.lamp});
    CHECK(done.unfiled == std::vector<Id>{made.bulb});
    CHECK(done.touched.size() == 2);
}

TEST_CASE_FIXTURE(Desk, "what an instance's file can't say is refused and the world is left alone") {
    auto made = lantern();
    auto loose = make("Loose"), plain = make("Plain");
    auto taken = lamp(), child = make("Child", taken);
    make("Squatter");
    create("{\"name\": \"Squatter\", \"id\": " + quoted(orrery::derive(taken, child)) + "}");
    auto holding = make("Shelf");
    create("{\"name\": \"Third\", \"parent\": " + quoted(holding) + ", \"prefab\": \"" + made.prefab + "\"}");

    auto from = [](Id id) { return "{\"from\": " + quoted(id) + "}"; };
    auto with = [](const std::string& more) { return "{\"name\": \"X\", " + more + "}"; };
    struct Refusal {
        const char* method;
        std::string text;
        const char* code;
        std::string path;
    };
    std::vector<Refusal> refusals{
        {"object.create", with(R"("prefab": "p_222222222222")"), "notFound", "prefab"},
        {"object.create", with("\"prefab\": \"" + made.prefab + "\", \"components\": {\"light\": {}}"), "invalid", "light"},
        {"object.create", with("\"parent\": " + quoted(made.bulb)), "invalid", "parent"},
        {"object.set", params(made.bulb, "name", "\"X\""), "invalid", "name"},
        {"object.set", params(made.bulb, "parent", "null"), "invalid", "parent"},
        {"object.set", params(loose, "parent", quoted(made.bulb)), "invalid", "parent"},
        {"object.delete", idOnly(made.bulb), "invalid", "id"},
        {"object.add", component(made.bulb, "transform"), "invalid", "component"},
        {"object.add", component(made.lamp, "transform"), "invalid", "component"},
        {"object.remove", component(made.bulb, "light"), "invalid", "component"},
        {"object.remove", component(made.lamp, "light"), "invalid", "component"},
        {"prefab.create", "{}", "invalid", "from"},
        {"prefab.create", from(Id::parse("e_222222222222").value()), "notFound", "from"},
        {"prefab.create", from(made.bulb), "invalid", "from"},
        {"prefab.create", from(made.lamp), "invalid", "from"},
        {"prefab.create", from(holding), "invalid", "from"},
        {"prefab.create", from(taken), "taken", "from"},
        {"prefab.create", "{\"from\": " + quoted(plain) + ", \"id\": \"" + made.prefab + "\"}", "taken", "id"},
        {"prefab.create", "{\"from\": " + quoted(plain) + ", \"id\": " + quoted(plain) + "}", "invalid", "id"},
    };

    auto before = orrery::hash(world);
    for (const auto& [method, text, code, path] : refusals) {
        CAPTURE(method);
        CAPTURE(text);
        auto done = run(method, text);
        REQUIRE_FALSE(done.ok());
        CHECK(done.error().code == code);
        CHECK(done.error().path == path);
        CHECK_FALSE(done.error().detail.empty());
        CHECK(orrery::hash(world) == before);
    }
    const auto refused = run("object.delete", idOnly(made.bulb)).error();
    CHECK(refused.detail.find(made.lamp.text()) != std::string::npos);

    // The instance's own object is renamed and moved like any other.
    CHECK(run("object.set", params(made.lamp, "name", "\"Torch\"")).ok());
    CHECK(run("object.set", params(made.lamp, "parent", quoted(loose))).ok());
}

TEST_CASE_FIXTURE(Desk, "getting an instance gives its values as well as its overrides") {
    auto made = lantern();
    REQUIRE(run("object.set", params(made.bulb, "light.lumens", "300")).ok());
    auto got = run("object.get", idOnly(made.lamp)).value().result;
    CHECK(got["prefab"] == Json(made.prefab));
    CHECK(got["overrides"][made.inner.text()]["light"]["lumens"] == Json(300.0));
    CHECK(got.has("light"));
}

TEST_CASE_FIXTURE(Desk, "applying the inverse of a command on an instance puts the world back") {
    auto room = make("Room");
    auto made = lantern(room);
    REQUIRE(run("object.set", params(made.bulb, "light.lumens", "300")).ok());
    REQUIRE(run("object.set", params(made.lamp, "light.lumens", "7")).ok());
    create("{\"name\": \"Moth\", \"parent\": " + quoted(made.lamp) + "}");
    auto plain = lamp(room);
    make("Shade", make("Frame", plain));

    undone("object.set", params(made.bulb, "light.lumens", "1"));
    undone("object.create", "{\"name\": \"Second\", \"prefab\": \"" + made.prefab + "\", \"parent\": " + quoted(room) + "}");
    undone("object.delete", idOnly(made.lamp));
    undone("object.delete", idOnly(room));
    undone("prefab.create", "{\"from\": " + quoted(plain) + "}");
}

TEST_CASE_FIXTURE(Desk, "a command without a maker is refused") {
    CHECK(run("object.create", R"({"name": "Lamp"})", "").error().path == "maker");
    CHECK(world.count() == 0);
}

TEST_CASE_FIXTURE(Desk, "describing with no params lists every method and component") {
    auto all = commands.describe(orrery::parse("{}").value());
    CHECK(all["methods"].asMap().size() == 9);
    CHECK(all["components"].asList().size() == 4);
    CHECK(commands.describe(orrery::parse(R"({"component": "light"})").value()) == orrery::describe(*schema.find("light")));
}

TEST_CASE_FIXTURE(Desk, "describing a method gives its params, and an unknown name gives null") {
    CHECK(commands.describe(orrery::parse(R"({"method": "object.set"})").value()).has("expect"));
    CHECK(commands.describe(orrery::parse(R"({"method": "object.fly"})").value()).isNull());
    CHECK(commands.describe(orrery::parse(R"({"component": "wings"})").value()).isNull());
}

TEST_CASE_FIXTURE(Desk, "reading commands are marked as not writing") {
    CHECK_FALSE(commands.writes("object.get"));
    CHECK_FALSE(commands.writes("object.list"));
    CHECK(commands.writes("object.set"));
}

TEST_CASE_FIXTURE(Desk, "a create with a bad value in its last component leaves no object behind") {
    schema.add<Zone>("zone", "", {orrery::field("radius", &Zone::radius)});
    REQUIRE(schema.all().back()->name == "zone");
    auto before = orrery::hash(world);
    auto made =
        run("object.create", R"({"name": "Lamp", "components": {"light": {"lumens": 1}, "transform": {}, "zone": {"radius": "wide"}}})");
    CHECK(made.error().code == "mismatch");
    CHECK(made.error().path == "zone.radius");
    CHECK(orrery::hash(world) == before);
}

TEST_CASE_FIXTURE(Desk, "a delete's undo refused partway can itself be undone") {
    auto room = make("Room");
    auto top = make("Link", room);
    auto bottom = top;
    for (int each = 1; each < 10; each++) bottom = make("Link", bottom);
    Id deep = make("Step");
    for (int each = 1; each < 95; each++) deep = make("Step", deep);

    auto deleted = run("object.delete", idOnly(top), "remy").value();
    REQUIRE(run("object.set", params(room, "parent", quoted(deep)), "otis").ok());
    auto before = orrery::hash(world);

    // Room is now 96 levels down, so four of the ten links fit under it.
    std::vector<orrery::Command> back;
    bool refused = false;
    for (const auto& undo : deleted.inverse) {
        auto held = orrery::hash(world);
        auto done = commands.apply(world, undo, ids);
        if (!done.ok()) {
            CHECK(done.error().code == "range");
            CHECK(orrery::hash(world) == held);
            refused = true;
            break;
        }
        back.insert(back.begin(), done.value().inverse.begin(), done.value().inverse.end());
    }
    REQUIRE(refused);
    CHECK(back.size() == 4);

    for (const auto& undo : back) CHECK(commands.apply(world, undo, ids).ok());
    CHECK(orrery::hash(world) == before);
}

TEST_CASE_FIXTURE(Desk, "a refused command says why and leaves the world alone") {
    auto room = make("Room"), id = lamp(room);
    auto missing = Id::parse("e_222222222222").value();
    auto here = quoted(id), gone = quoted(missing);
    auto with = [](const std::string& more) { return "{\"name\": \"X\", " + more + "}"; };

    struct Refusal {
        const char* method;
        std::string text;
        const char* code;
        const char* path;
    };
    std::vector<Refusal> refusals{
        {"object.fly", "{}", "unknown", "method"},

        {"object.create", "{}", "invalid", "name"},
        {"object.create", R"({"name": 5})", "mismatch", "name"},
        {"object.create", with("\"id\": " + here), "taken", "id"},
        {"object.create", with(R"("id": "lamp")"), "invalid", "id"},
        {"object.create", with(R"("id": "s_222222222222")"), "invalid", "id"},
        {"object.create", with("\"parent\": " + gone), "notFound", "parent"},
        {"object.create", with(R"("parent": 5)"), "invalid", "parent"},
        {"object.create", with(R"("components": [])"), "mismatch", "components"},
        {"object.create", with(R"("components": {"wings": {}})"), "unknown", "wings"},
        {"object.create", with(R"("components": {"parent": "e_222222222222"})"), "unknown", "parent"},
        {"object.create", with(R"("components": {"prefab": "p_222222222222"})"), "unknown", "prefab"},
        {"object.create", with(R"("components": {"v": 9})"), "unknown", "v"},
        {"object.create", with(R"("components": {"light": 5})"), "mismatch", "light"},
        {"object.create", with(R"("components": {"light": {"mass": 1}})"), "unknown", "light.mass"},
        {"object.create", with(R"("components": {"light": {"lumens": -1}})"), "range", "light.lumens"},

        {"object.delete", "{}", "invalid", "id"},
        {"object.delete", idOnly(missing), "notFound", "id"},

        {"object.set", "{\"id\": " + here + ", \"path\": \"parent\"}", "invalid", "value"},
        {"object.set", "{\"id\": " + here + ", \"value\": 1}", "invalid", "path"},
        {"object.set", params(missing, "name", "\"X\""), "notFound", "id"},
        {"object.set", params(id, "light", "1"), "unknown", "light"},
        {"object.set", params(id, "light.lumens", "\"dim\""), "mismatch", "light.lumens"},
        {"object.set", params(id, "light.lumens", "-1"), "range", "light.lumens"},
        {"object.set", params(id, "transform.position", "[1, 2, 3]"), "notFound", "transform.position"},
        {"object.set", params(id, "light.lumens", "1", "\"dim\""), "mismatch", "light.lumens"},
        {"object.set", params(id, "name", "5"), "mismatch", "name"},
        {"object.set", params(id, "name", "\"X\"", "\"Lantern\""), "stale", "name"},
        {"object.set", params(id, "parent", "5"), "invalid", "parent"},
        {"object.set", params(id, "parent", "null", "null"), "stale", "parent"},
        {"object.set", params(id, "parent", "null", "\"top\""), "invalid", "parent"},
        {"object.set", params(id, "parent", gone), "notFound", "parent"},
        {"object.set", params(room, "parent", here), "cycle", "parent"},

        {"object.add", component(id, "light"), "taken", "light"},
        {"object.add", component(id, "wings"), "unknown", "wings"},
        {"object.add", component(missing, "light"), "notFound", "id"},
        {"object.add", idOnly(id), "invalid", "component"},

        {"object.remove", component(id, "transform"), "notFound", "transform"},
        {"object.remove", component(id, "wings"), "unknown", "wings"},
        {"object.remove", component(missing, "light"), "notFound", "id"},
        {"object.remove", idOnly(id), "invalid", "component"},

        {"object.get", idOnly(missing), "notFound", "id"},
        {"object.list", "{\"under\": " + gone + "}", "notFound", "under"},
        {"object.list", R"({"under": null})", "invalid", "under"},
    };

    auto before = orrery::hash(world);
    for (const auto& [method, text, code, path] : refusals) {
        CAPTURE(method);
        CAPTURE(text);
        auto done = run(method, text);
        REQUIRE_FALSE(done.ok());
        CHECK(done.error().code == code);
        CHECK(done.error().path == path);
        CHECK_FALSE(done.error().detail.empty());
        CHECK(orrery::hash(world) == before);
    }
}

TEST_CASE_FIXTURE(Desk, "an expected value is compared as the field would hold it") {
    auto id = lamp();
    CHECK(run("object.set", params(id, "light.lumens", "450", "800")).ok());
    CHECK(run("object.set", params(id, "name", "\"Lantern\"", "\"Lamp\"")).ok());
    CHECK(run("object.set", params(id, "parent", "null", "null")).ok());
}

TEST_CASE_FIXTURE(Desk, "a misspelled param is refused as unknown and the value stays") {
    auto id = lamp();
    auto text = params(id, "light.lumens", "450");
    text.insert(text.size() - 1, ", \"expct\": 100");
    auto set = run("object.set", text);
    REQUIRE_FALSE(set.ok());
    CHECK(set.error().code == "unknown");
    CHECK(set.error().path == "expct");
    CHECK(world.get(id, "light", "lumens").value() == orrery::Json(800.0));
}

TEST_CASE_FIXTURE(Desk, "moving an object that was at the top reports null as its old parent") {
    auto id = lamp();
    CHECK(run("object.set", params(id, "parent", "null")).value().result["was"].isNull());
}

TEST_CASE_FIXTURE(Desk, "a change reports what it touched and which files to write or remove") {
    auto room = make("Room");
    auto made = run("object.create", R"({"name": "Lamp"})").value();
    auto id = Id::parse(made.result["id"].asText()).value();
    REQUIRE(made.touched.size() == 1);
    CHECK(made.touched[0].path == "");

    auto added = run("object.add", component(id, "light")).value();
    CHECK(added.touched[0].path == "light");
    CHECK(added.saved == std::vector<Id>{id});
    CHECK(added.result == orrery::parse("{}").value());
    CHECK(run("object.remove", component(id, "light")).value().touched[0].path == "light");

    REQUIRE(run("object.set", params(id, "parent", quoted(room))).ok());
    auto deleted = run("object.delete", idOnly(room)).value();
    std::vector<Id> both{room, id};
    std::ranges::sort(both);
    CHECK(deleted.erased == both);
    CHECK(deleted.saved.empty());
    CHECK(deleted.result["deleted"] == Json(Json::List{both[0].text(), both[1].text()}));
    REQUIRE(deleted.touched.size() == 2);
    CHECK(deleted.touched[0].path == "");
    CHECK(deleted.touched[1].path == "");
}

TEST_CASE_FIXTURE(Desk, "getting an object gives what its file would hold") {
    auto room = make("Room"), id = lamp(room);
    auto got = run("object.get", idOnly(id)).value();
    auto file = "{\"id\": " + quoted(id) + ", \"light\": {}, \"name\": \"Lamp\", \"parent\": " + quoted(room) + ", \"v\": 1}";
    CHECK(got.result == orrery::parse(file).value());
    CHECK(got.saved.empty());
    CHECK(got.inverse.empty());
}

TEST_CASE_FIXTURE(Desk, "listing under an object gives everything below it and leaves it out") {
    auto room = make("Room"), shelf = make("Shelf", room), book = make("Book", shelf);
    make("Elsewhere");
    auto under = run("object.list", "{\"under\": " + quoted(room) + "}").value().result["objects"];
    REQUIRE(under.asList().size() == 2);
    CHECK(under[0]["id"].asText() == std::min(shelf, book).text());
    CHECK(under[1]["id"].asText() == std::max(shelf, book).text());
    CHECK(under[0]["name"].asText() == (shelf < book ? "Shelf" : "Book"));
    CHECK(run("object.list", "{}").value().result["objects"].asList().size() == 4);
}

TEST_CASE_FIXTURE(Desk, "a new object's params are never treated as an old file") {
    migrations.add("object", 1, [](Json& file) { file["name"] = "Lifted"; });
    auto id = make("Lamp");
    CHECK(world.name(id) == "Lamp");
}

TEST_CASE_FIXTURE(Desk, "a delete that can't record one object removes none of them") {
    auto room = make("Room"), id = lamp(room);
    make("Shelf", room);
    // Only a system can leave this behind, and no file or command could carry it back.
    world.edit<orrery::Light>(id)->lumens = std::numeric_limits<double>::quiet_NaN();
    auto before = orrery::hash(world);
    CHECK(run("object.delete", idOnly(room)).error().code == "invalid");
    CHECK(orrery::hash(world) == before);
}

TEST_CASE_FIXTURE(Desk, "setting text a file can't hold is refused and the object can still be read") {
    schema.add<Sign>("sign", "", {orrery::field("label", &Sign::label)});
    auto id = lamp();
    REQUIRE(run("object.add", component(id, "sign")).ok());
    auto before = orrery::hash(world);

    // Built by hand, as the command line does with a value that isn't JSON. parse would never give this.
    Json bad(std::string("\xff"));
    for (std::string path : {"name", "sign.label"}) {
        for (const char* key : {"value", "expect"}) {
            CAPTURE(path);
            CAPTURE(key);
            Json given = Json::Map{{"id", id.text()}, {"path", path}, {"value", "Lantern"}};
            given[key] = bad;
            auto done = commands.apply(world, {"object.set", given, "remy"}, ids);
            REQUIRE_FALSE(done.ok());
            CHECK(done.error().code == "invalid");
            CHECK(done.error().path == path);
            CHECK(orrery::hash(world) == before);
        }
    }
    CHECK(run("object.get", idOnly(id)).ok());
}

TEST_CASE_FIXTURE(Desk, "an asset's ID is refused where a command wants an object or a prefab") {
    auto id = lamp();
    std::string asset = "\"a_7f3k2m9q4d1x\"";
    struct Refusal {
        const char* method;
        std::string text;
        const char* code;
        const char* path;
    };
    std::vector<Refusal> refusals{
        {"object.create", "{\"name\": \"X\", \"id\": " + asset + "}", "invalid", "id"},
        {"object.create", "{\"name\": \"X\", \"parent\": " + asset + "}", "invalid", "parent"},
        {"object.set", "{\"id\": " + asset + ", \"path\": \"name\", \"value\": \"X\"}", "notFound", "id"},
        {"object.set", params(id, "parent", asset), "notFound", "parent"},
        {"object.delete", "{\"id\": " + asset + "}", "notFound", "id"},
        {"prefab.create", "{\"from\": " + quoted(id) + ", \"id\": " + asset + "}", "invalid", "id"},
    };

    auto before = orrery::hash(world);
    for (const auto& [method, text, code, path] : refusals) {
        CAPTURE(method);
        CAPTURE(text);
        auto done = run(method, text);
        REQUIRE_FALSE(done.ok());
        CHECK(done.error().code == code);
        CHECK(done.error().path == path);
        CHECK(orrery::hash(world) == before);
    }
}

namespace {

const char* const turnedUp = "[0, 0.25881904510252074, 0, 0.9659258262890683]";  // 30 degrees about Y
const char* const tippedOver = "[0.3420201433256687, 0, 0, 0.9396926207859084]"; // 40 degrees about X

void samePose(const orrery::Mat4& before, const orrery::Mat4& after) {
    for (int cell = 0; cell < 16; cell++) {
        CAPTURE(cell);
        CHECK(std::abs(before.cell[cell] - after.cell[cell]) < 1e-9);
    }
}

} // namespace

TEST_CASE_FIXTURE(Desk, "an object moved under a turned parent stays where it stood") {
    auto outer = placed("Outer", std::string("{\"rotation\": ") + tippedOver + ", \"scale\": [2, 2, 2]}");
    auto table = placed("Table", std::string("{\"position\": [3, 1, -2], \"rotation\": ") + turnedUp + "}", outer);
    auto id = placed("Lamp", std::string("{\"position\": [1, 2, 3], \"rotation\": ") + tippedOver + "}");

    const auto before = orrery::pose(world, id);
    auto done = run("object.move", moving(id, table)).value();

    CHECK(world.parent(id) == table);
    samePose(before, orrery::pose(world, id));
    CHECK(done.result["transform"].has("position"));
    CHECK(done.result["transform"].has("rotation"));
    CHECK(done.result["transform"].has("scale"));
    CHECK(done.saved == std::vector<Id>{id});
}

TEST_CASE_FIXTURE(Desk, "an object can't be moved under its own child") {
    auto top = placed("Table", "{\"position\": [1, 0, 0]}");
    auto child = placed("Lamp", "{\"position\": [0, 1, 0]}", top);
    const auto before = orrery::hash(world);

    CHECK(run("object.move", moving(top, child)).error().code == "cycle");
    CHECK(run("object.move", moving(top, top)).error().code == "cycle");
    CHECK(orrery::hash(world) == before);
}

TEST_CASE_FIXTURE(Desk, "an inner object of an instance can't be moved out") {
    auto made = lantern();
    const auto before = orrery::hash(world);

    const auto refused = run("object.move", moving(made.bulb, {}));

    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "invalid");
    CHECK(refused.error().detail == run("object.set", params(made.bulb, "parent", "null")).error().detail);
    CHECK(orrery::hash(world) == before);
}

TEST_CASE_FIXTURE(Desk, "an object with no transform moves and gains none") {
    auto table = placed("Table", "{\"position\": [1, 0, 0]}");
    auto id = lamp();

    auto done = run("object.move", moving(id, table)).value();

    CHECK(world.parent(id) == table);
    CHECK(world.components(id) == std::vector<std::string>{"light"});
    CHECK(done.result["transform"] == Json(Json::Map()));
    REQUIRE(done.touched.size() == 1);
    CHECK(done.touched.front().path == "parent");
}

TEST_CASE_FIXTURE(Desk, "a move under an unturned parent leaves the rotation as it was written") {
    auto table = placed("Table", "{\"position\": [1, 0, 0]}");
    auto bigger = placed("Bench", "{\"scale\": [2, 2, 2]}");

    // Its signs turned round, then a length of 2, under a parent that moves it or stretches it evenly.
    for (const char* rotation : {"[0, -0.6, 0, -0.8]", "[0, 1.2, 0, 1.6]"}) {
        for (Id parent : {table, bigger}) {
            CAPTURE(rotation);
            auto id = placed("Lamp", std::string("{\"rotation\": ") + rotation + "}");
            const auto was = world.get(id, "transform", "rotation").value();

            auto done = run("object.move", moving(id, parent)).value();

            CHECK_FALSE(done.result["transform"].has("rotation"));
            CHECK(world.get(id, "transform", "rotation").value() == was);
        }
    }

    // A mirror that isn't on X, and a scale of 0, would both be written another way by a move that turned nothing.
    for (const char* transform : {"{\"scale\": [1, 1, -1]}", "{\"rotation\": [0, 0.6, 0, 0.8], \"scale\": [0, 0, 0]}"}) {
        CAPTURE(transform);
        auto id = placed("Lamp", transform);

        auto done = run("object.move", moving(id, table)).value();

        CHECK_FALSE(done.result["transform"].has("rotation"));
        CHECK_FALSE(done.result["transform"].has("scale"));
        CHECK(done.result["transform"].has("position"));
    }
}

TEST_CASE_FIXTURE(Desk, "a given transform writes only the parts that differ") {
    auto id = placed("Lamp", "{\"position\": [1, 2, 3]}");

    auto done = run("object.move", moving(id, {}, "{\"position\": [1, 2, 3], \"scale\": [2, 2, 2]}")).value();

    CHECK(done.result["transform"] == Json(Json::Map{{"scale", Json::List{2.0, 2.0, 2.0}}}));
    REQUIRE(done.touched.size() == 2);
    CHECK(done.touched.back().path == "transform.scale");
    CHECK(done.inverse.front().params["transform"] == Json(Json::Map{{"scale", Json::List{1.0, 1.0, 1.0}}}));
}

TEST_CASE_FIXTURE(Desk, "a move refused for its parent or its transform leaves the world as it was") {
    auto table = placed("Table", "{\"position\": [1, 0, 0]}");
    auto id = placed("Lamp", "{\"position\": [0, 1, 0]}");
    auto bare = lamp();
    auto made = lantern();
    const Id gone = Id::parse("e_222222222222").value();
    const auto given = [&](const std::string& transform) { return moving(id, table, transform); };
    const auto before = orrery::hash(world);

    struct Refusal {
        std::string text;
        const char* code;
        const char* path;
    };
    const std::vector<Refusal> refusals{
        {idOnly(id), "invalid", "parent"},
        {moving(id, gone), "notFound", "parent"},
        {moving(id, made.bulb), "invalid", "parent"},
        {given("[1]"), "mismatch", "transform"},
        {given("{\"size\": [1, 1, 1]}"), "unknown", "transform.size"},
        {given("{\"position\": [2, 2, 2], \"scale\": 4}"), "mismatch", "transform.scale"},
        // As object.set refuses a field of a component the object doesn't have.
        {moving(bare, table, "{\"position\": [1, 1, 1]}"), "notFound", "transform.position"},
    };

    for (const auto& [text, code, path] : refusals) {
        CAPTURE(text);
        const auto done = run("object.move", text);
        REQUIRE_FALSE(done.ok());
        CHECK(done.error().code == code);
        CHECK(done.error().path == path);
        CHECK(orrery::hash(world) == before);
    }
}

TEST_CASE_FIXTURE(Desk, "a move that would need numbers too big to hold is refused") {
    auto tiny = placed("Speck", "{\"scale\": [1e-100, 1e-100, 1e-100]}");
    auto id = placed("Lamp", "{\"position\": [1e250, 0, 0]}");
    const auto before = orrery::hash(world);

    CHECK(run("object.move", moving(id, tiny)).error().code == "range");
    CHECK(orrery::hash(world) == before);
}
