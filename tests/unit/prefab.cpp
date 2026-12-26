#include "project/prefab.h"
#include "core/hash.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "desk.h"
#include "hub/hub.h"
#include "project/project.h"
#include "project/validate.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

using orrery::Id;
using orrery::Json;
using orrery::Prefab;
using orrery::Project;
using orrery::Record;
namespace files = std::filesystem;

namespace {

// No builtin component holds an ID, so this one is here to point between a prefab's objects.
struct Switch {
    Id target;
};

Id id(const char* text) { return Id::parse(text).value(); }

const Id root = id("e_7f3k2m9q4d1x"), bulb = id("e_3c5g7j9m1p2r"), lampId = id("p_4n8t1v6w2y5z"), first = id("e_0a1b2c3d4e5f"),
         second = id("e_6g7h8j9k0m1n"), shelf = id("e_2b8d1x0c9k3m"), tall = id("e_9d1f3h5j7k9m"), scene = id("s_1h0vse000000"),
         attic = id("s_2att1c000000");

Record object(Id own, const std::string& name, Id parent = {}) {
    Record made;
    made.id = own;
    made.name = name;
    made.parent = parent;
    return made;
}

Prefab lampPrefab() {
    Prefab prefab{lampId, "Lamp", root, {}};
    prefab.objects[root] = object(root, "Lamp");
    prefab.objects[root].components["transform"] = Json::Map();
    prefab.objects[bulb] = object(bulb, "Bulb", root);
    prefab.objects[bulb].components["light"] = Json::Map();
    return prefab;
}

Record instance(Id own, const std::string& overrides = "{}", Id parent = {}) {
    auto made = object(own, "Lamp", parent);
    made.prefab = lampId;
    made.overrides = orrery::parse(overrides).value();
    return made;
}

const std::string dim = R"({"e_3c5g7j9m1p2r": {"light": {"lumens": 300.0}}})";

// A chain of this many objects, the first at the root.
Prefab chain(int levels) {
    Prefab prefab{lampId, "Chain", Id{1}, {}};
    for (int each = 1; each <= levels; each++)
        prefab.objects[Id{uint64_t(each)}] = object(Id{uint64_t(each)}, "Link", Id{uint64_t(each - 1)});
    return prefab;
}

struct Lamps {
    orrery::Schema schema;
    orrery::Migrations migrations;

    Lamps() {
        orrery::builtin(schema);
        schema.add<Switch>("switch", "", {orrery::field("target", &Switch::target)});
    }

    void placed(orrery::World& world, const Record& record, const Prefab& prefab = lampPrefab()) {
        REQUIRE(orrery::place(world, prefab, record).ok());
    }
    Record taken(const orrery::World& world, Id own) { return orrery::take(world, own, migrations).value(); }
};

// A project with one scene and nothing in it yet.
struct Shelf : Lamps {
    files::path folder = files::temp_directory_path() / ("orrery prefab " + std::to_string(orrery::platform::pid()));

    Shelf() {
        files::remove_all(folder);
        REQUIRE(Project::create(folder, "Test", migrations).ok());
        addScene(scene);
    }
    ~Shelf() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    Project project() const { return Project::open(folder).value(); }
    void addScene(Id in) {
        spill(folder / "scenes" / in.text() / "scene.json", "{\n  \"id\": \"" + in.text() + "\",\n  \"name\": \"Room\",\n  \"v\": 1\n}\n");
    }
    void keep(const Prefab& prefab) { REQUIRE(project().savePrefab(prefab).ok()); }
    void put(const Record& record, Id in = scene) { REQUIRE(project().save(in, record).ok()); }
    files::path prefabFile() const { return folder / "prefabs" / (lampId.text() + ".json"); }
    std::string at(Id own, Id in = scene) const { return "scenes/" + in.text() + "/objects/" + own.text() + ".json"; }

    std::vector<std::string> problems() {
        std::vector<std::string> lines;
        for (const auto& problem : orrery::validate(project(), schema, migrations))
            lines.push_back(problem.file + " " + problem.code + " " + problem.path);
        return lines;
    }
    std::vector<Id> gathered() {
        std::vector<Id> every;
        for (const auto& record : orrery::gather(project(), scene, schema, migrations).records) every.push_back(record.id);
        return every;
    }
};

using Lines = std::vector<std::string>;

template <class T> void refused(const orrery::Result<T>& outcome, const std::string& code, const std::string& path) {
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == code);
    CHECK(outcome.error().path == path);
    CHECK_FALSE(outcome.error().detail.empty());
}

} // namespace

TEST_CASE("a prefab file keeps its objects in a map keyed by ID") {
    CHECK(orrery::writePrefab(lampPrefab()) == "{\n"
                                               "  \"id\": \"p_4n8t1v6w2y5z\",\n"
                                               "  \"name\": \"Lamp\",\n"
                                               "  \"objects\": {\n"
                                               "    \"e_3c5g7j9m1p2r\": {\n"
                                               "      \"light\": {},\n"
                                               "      \"name\": \"Bulb\",\n"
                                               "      \"parent\": \"e_7f3k2m9q4d1x\"\n"
                                               "    },\n"
                                               "    \"e_7f3k2m9q4d1x\": {\n"
                                               "      \"name\": \"Lamp\",\n"
                                               "      \"transform\": {}\n"
                                               "    }\n"
                                               "  },\n"
                                               "  \"root\": \"e_7f3k2m9q4d1x\",\n"
                                               "  \"v\": 1\n"
                                               "}\n");
}

TEST_CASE_FIXTURE(Lamps, "a prefab's file reads back to the same bytes") {
    auto text = orrery::writePrefab(lampPrefab());
    CHECK(orrery::writePrefab(orrery::readPrefab(text, schema, migrations).value()) == text);
}

TEST_CASE_FIXTURE(Lamps, "a prefab file that isn't a sound tree is refused with where") {
    const std::string head = R"({"id": "p_4n8t1v6w2y5z", "name": "Lamp", "root": "e_7f3k2m9q4d1x", "v": 1, "objects": {)";
    const std::string top = R"("e_7f3k2m9q4d1x": {"name": "Lamp"})";
    auto with = [&](const std::string& more) { return orrery::readPrefab(head + top + ", " + more + "}}", schema, migrations); };
    auto under = [&](const std::string& more) {
        return with(R"("e_3c5g7j9m1p2r": {"name": "Bulb", "parent": "e_7f3k2m9q4d1x", )" + more + "}");
    };
    const std::string at = "objects.e_3c5g7j9m1p2r";

    refused(under(R"("light": {"lumens": -1})"), "range", at + ".light.lumens");
    refused(under(R"("light": {"mass": 1})"), "unknown", at + ".light.mass");
    refused(under(R"("wings": {})"), "unknown", at + ".wings");
    refused(under(R"("v": 1)"), "unknown", at + ".v");
    refused(under(R"("id": "e_3c5g7j9m1p2r")"), "unknown", at + ".id");
    refused(under(R"("prefab": "p_4n8t1v6w2y5z")"), "invalid", at + ".prefab");
    refused(under(R"("overrides": {})"), "invalid", at + ".overrides");
    refused(with(R"("e_3c5g7j9m1p2r": {"parent": "e_7f3k2m9q4d1x"})"), "invalid", at + ".name");
    refused(with(R"("e_3c5g7j9m1p2r": {"name": "Bulb"})"), "invalid", at + ".parent");
    refused(with(R"("e_3c5g7j9m1p2r": {"name": "Bulb", "parent": "e_2b8d1x0c9k3m"})"), "notFound", at + ".parent");
    refused(with(R"("e_3c5g7j9m1p2r": 5)"), "mismatch", at);
    refused(with(R"("bulb": {})"), "invalid", "objects.bulb");
    // Two that hold each other have parents, and neither hangs from the root.
    refused(with(R"("e_3c5g7j9m1p2r": {"name": "A", "parent": "e_2b8d1x0c9k3m"},
                    "e_2b8d1x0c9k3m": {"name": "B", "parent": "e_3c5g7j9m1p2r"})"),
            "cycle", "objects.e_2b8d1x0c9k3m.parent");

    auto read = [&](const std::string& text) { return orrery::readPrefab(text, schema, migrations); };
    refused(read(head + R"("e_3c5g7j9m1p2r": {"name": "Bulb"}}})"), "notFound", "root");
    refused(read(head + R"("e_7f3k2m9q4d1x": {"name": "Lamp", "parent": "e_7f3k2m9q4d1x"}}})"), "invalid", "objects.e_7f3k2m9q4d1x.parent");
    refused(read(R"({"id": "p_4n8t1v6w2y5z", "name": "Lamp", "root": "e_7f3k2m9q4d1x", "v": 1})"), "invalid", "objects");
    refused(read(R"({"id": "p_4n8t1v6w2y5z", "name": 1, "objects": {}, "root": "e_7f3k2m9q4d1x", "v": 1})"), "mismatch", "name");
    refused(read(R"({"id": "e_7f3k2m9q4d1x", "name": "Lamp", "objects": {}, "root": "e_7f3k2m9q4d1x", "v": 1})"), "invalid", "id");
    refused(read(head + top + R"(}, "extra": 1})"), "unknown", "extra");
    refused(read("{"), "invalid", "");

    CHECK(orrery::readPrefab(orrery::writePrefab(chain(100)), schema, migrations).ok());
    refused(orrery::readPrefab(orrery::writePrefab(chain(101)), schema, migrations), "range", "objects." + Id{101}.text() + ".parent");
}

TEST_CASE_FIXTURE(Lamps, "an old prefab file is lifted as it's read") {
    migrations.add("prefab", 1, [](Json& file) {
        file["name"] = file["label"];
        file.erase("label");
    });
    auto read = orrery::readPrefab(
        R"({"id": "p_4n8t1v6w2y5z", "label": "Lamp", "objects": {"e_7f3k2m9q4d1x": {"name": "Lamp"}}, "root": "e_7f3k2m9q4d1x", "v": 1})",
        schema, migrations);
    CHECK(read.value().name == "Lamp");
    CHECK(read.value().version == 2);
}

TEST_CASE_FIXTURE(Lamps, "two instances of one prefab get different objects with stable IDs") {
    orrery::World world(schema);
    placed(world, instance(first));
    placed(world, instance(second));
    CHECK(world.count() == 4);
    auto lit = orrery::derive(first, bulb);
    CHECK(world.name(lit) == "Bulb");
    CHECK(world.parent(lit) == first);
    CHECK(orrery::derive(first, bulb) == lit);
    CHECK(orrery::derive(second, bulb) != lit);
    CHECK(lit.kind() == Id::Kind::object);
    // Written out, as a project's overrides and references hold on to what derive gives.
    CHECK(lit.bits == (0xffffffffffffffffu >> 4 & orrery::fnv("e_0a1b2c3d4e5f/e_3c5g7j9m1p2r")));
}

TEST_CASE_FIXTURE(Lamps, "an override changes one instance and leaves the other at the prefab's value") {
    orrery::World world(schema);
    placed(world, instance(first, dim));
    placed(world, instance(second));
    CHECK(world.get(orrery::derive(first, bulb), "light", "lumens").value() == Json(300.0));
    CHECK(world.get(orrery::derive(second, bulb), "light", "lumens").value() == Json(800.0));
}

TEST_CASE_FIXTURE(Lamps, "a world with an instance hashes the same as one built object by object") {
    orrery::World world(schema), built(schema);
    placed(world, instance(first, dim));
    REQUIRE(built.create(first, "Lamp").ok());
    REQUIRE(built.add(first, "transform").ok());
    auto lit = orrery::derive(first, bulb);
    REQUIRE(built.create(lit, "Bulb", first).ok());
    REQUIRE(built.add(lit, "light").ok());
    REQUIRE(built.set(lit, "light", "lumens", 300.0).ok());
    CHECK(orrery::hash(world) == orrery::hash(built));
}

TEST_CASE_FIXTURE(Lamps, "an instance is taken back as the record its file holds") {
    orrery::World world(schema);
    REQUIRE(world.create(shelf, "Shelf").ok());
    // A value on the root, and one that is the component's default where the prefab says otherwise.
    auto prefab = lampPrefab();
    prefab.objects[bulb].components["light"] = orrery::parse(R"({"lumens": 500.0})").value();
    auto record = instance(first, R"({"e_3c5g7j9m1p2r": {"light": {"lumens": 800.0}},
                                      "e_7f3k2m9q4d1x": {"transform": {"position": [1.0, 2.0, 3.0]}}})",
                           shelf);
    placed(world, record, prefab);
    CHECK(orrery::writeObject(taken(world, first)) == orrery::writeObject(record));
}

TEST_CASE_FIXTURE(Lamps, "a value set back to the prefab's own drops out of the file") {
    orrery::World world(schema);
    placed(world, instance(first, dim));
    REQUIRE(world.set(orrery::derive(first, bulb), "light", "lumens", 800.0).ok());
    CHECK(orrery::writeObject(taken(world, first)) == orrery::writeObject(instance(first)));
}

TEST_CASE_FIXTURE(Lamps, "an inner object is taken with its values and no prefab") {
    orrery::World world(schema);
    placed(world, instance(first, dim));
    auto lit = taken(world, orrery::derive(first, bulb));
    CHECK_FALSE(lit.prefab);
    CHECK(lit.parent == first);
    CHECK(lit.components["light"]["lumens"] == Json(300.0));
    // And the instance's own object with its values, which its file doesn't hold.
    CHECK(orrery::plain(world, first, migrations).value().components.contains("transform"));
}

TEST_CASE_FIXTURE(Lamps, "an instance holding what its file can't is refused with whose value it is") {
    orrery::World world(schema);
    placed(world, instance(first));
    auto lit = orrery::derive(first, bulb);
    world.edit<orrery::Light>(lit)->lumens = std::numeric_limits<double>::quiet_NaN();
    refused(orrery::take(world, first, migrations), "invalid", "overrides.e_3c5g7j9m1p2r.light.lumens");
    world.edit<orrery::Light>(lit)->lumens = 800;

    REQUIRE(world.add(lit, "transform").ok());
    refused(orrery::take(world, first, migrations), "invalid", "overrides.e_3c5g7j9m1p2r");
    REQUIRE(world.remove(lit, "transform").ok());
    REQUIRE(world.remove(first, "transform").ok());
    refused(orrery::take(world, first, migrations), "invalid", "overrides.e_7f3k2m9q4d1x");
}

TEST_CASE_FIXTURE(Lamps, "a derived ID that is already in the world is refused and the world is left alone") {
    orrery::World world(schema);
    REQUIRE(world.create(orrery::derive(first, bulb), "Squatter").ok());
    auto before = orrery::hash(world);
    refused(orrery::place(world, lampPrefab(), instance(first)), "taken", "id");
    CHECK(world.count() == 1);
    CHECK(orrery::hash(world) == before);

    // And the other way round.
    placed(world, instance(second));
    refused(orrery::put(world, object(orrery::derive(second, bulb), "Late")), "taken", "id");
}

TEST_CASE_FIXTURE(Lamps, "what an instance says that its prefab has no place for is refused with its path") {
    orrery::World world(schema);
    auto refusal = [&](const Record& record, const std::string& code, const std::string& path) {
        CAPTURE(path);
        refused(orrery::place(world, lampPrefab(), record), code, path);
    };
    refusal(instance(first, R"({"e_2b8d1x0c9k3m": {"light": {"lumens": 1.0}}})"), "notFound", "overrides.e_2b8d1x0c9k3m");
    refusal(instance(first, R"({"e_7f3k2m9q4d1x": {"light": {"lumens": 1.0}}})"), "notFound", "overrides.e_7f3k2m9q4d1x.light");
    auto own = instance(first, dim);
    own.components["light"] = Json::Map();
    refusal(own, "invalid", "light");
    refusal(instance(first, "{}", shelf), "notFound", "parent");
    CHECK(world.count() == 0);
}

TEST_CASE_FIXTURE(Lamps, "a reference inside a prefab points at the instance's own copy") {
    auto prefab = lampPrefab();
    prefab.objects[root].components["switch"] = Json::Map{{"target", bulb.text()}};
    prefab.objects[bulb].components["switch"] = Json::Map{{"target", root.text()}};
    orrery::World world(schema);
    placed(world, instance(first), prefab);
    auto lit = orrery::derive(first, bulb);
    CHECK(world.get(first, "switch", "target").value() == Json(lit.text()));
    CHECK(world.get(lit, "switch", "target").value() == Json(first.text()));
    CHECK(orrery::writeObject(taken(world, first)) == orrery::writeObject(instance(first)));

    // An override is left as it's written, even when it names an object of the prefab.
    auto record = instance(second, R"({"e_7f3k2m9q4d1x": {"switch": {"target": "e_3c5g7j9m1p2r"}}})");
    placed(world, record, prefab);
    CHECK(world.get(second, "switch", "target").value() == Json(bulb.text()));
    CHECK(orrery::writeObject(taken(world, second)) == orrery::writeObject(record));
}

TEST_CASE_FIXTURE(Lamps, "only its prefab puts an object under an inner object") {
    orrery::World world(schema);
    placed(world, instance(first));
    auto lit = orrery::derive(first, bulb);
    refused(orrery::put(world, object(shelf, "Moth", lit)), "invalid", "parent");
    refused(orrery::place(world, lampPrefab(), instance(second, "{}", lit)), "invalid", "parent");
    CHECK(world.count() == 2);
    CHECK(orrery::put(world, object(shelf, "Moth", first)).ok());
}

TEST_CASE_FIXTURE(Lamps, "an instance is loaded from the prefabs it's given") {
    orrery::World world(schema);
    refused(orrery::put(world, instance(first), orrery::Prefabs{}), "notFound", "prefab");
    CHECK(world.count() == 0);
    REQUIRE(orrery::put(world, instance(first), orrery::Prefabs{{lampId, lampPrefab()}}).ok());
    REQUIRE(orrery::put(world, object(shelf, "Shelf"), orrery::Prefabs{}).ok());
    CHECK(world.count() == 3);
}

TEST_CASE_FIXTURE(Lamps, "an instance its prefab makes too deep is refused and nothing is placed") {
    orrery::World world(schema);
    REQUIRE(world.create(shelf, "Shelf").ok());
    refused(orrery::place(world, chain(100), instance(first, "{}", shelf)), "range", "parent");
    CHECK(world.count() == 1);
}

TEST_CASE_FIXTURE(Lamps, "an override with nothing in it goes when the file is next written") {
    auto text = [](const std::string& overrides) {
        return R"({"id": "e_0a1b2c3d4e5f", "name": "Lamp", "overrides": )" + overrides + R"(, "prefab": "p_4n8t1v6w2y5z", "v": 1})";
    };
    for (auto empty : {R"({"e_3c5g7j9m1p2r": {}})", R"({"e_3c5g7j9m1p2r": {"light": {}}})", R"({"e_2b8d1x0c9k3m": {}})"}) {
        CAPTURE(empty);
        auto record = orrery::readObject(text(empty), schema, migrations).value();
        CHECK(orrery::writeObject(record) == orrery::writeObject(instance(first)));
    }
}

TEST_CASE_FIXTURE(Shelf, "a prefab is saved under its ID, listed, read back and taken away") {
    CHECK(project().prefabs().empty());
    auto other = lampPrefab();
    other.id = id("p_111111111111");
    keep(lampPrefab());
    keep(other);
    spill(folder / "prefabs" / "notes.json", "{}");
    CHECK(project().prefabs() == std::vector<Id>{other.id, lampId});
    CHECK(slurp(prefabFile()) == orrery::writePrefab(lampPrefab()));
    CHECK(orrery::writePrefab(project().prefab(lampId, schema, migrations).value()) == slurp(prefabFile()));

    REQUIRE(project().erasePrefab(lampId).ok());
    CHECK_FALSE(files::exists(prefabFile()));
    refused(project().prefab(lampId, schema, migrations), "notFound", "prefabs/p_4n8t1v6w2y5z.json");
}

TEST_CASE_FIXTURE(Shelf, "a prefab's file that claims another ID is refused and isn't loaded") {
    spill(folder / "prefabs" / "p_111111111111.json", orrery::writePrefab(lampPrefab()));
    refused(project().prefab(id("p_111111111111"), schema, migrations), "invalid", "prefabs/p_111111111111.json");
    CHECK(orrery::readPrefabs(project(), schema, migrations).empty());
    CHECK(problems() == Lines{"prefabs/p_111111111111.json invalid id"});
}

TEST_CASE_FIXTURE(Shelf, "sweeping clears a prefab's temporary file and leaves other ones") {
    auto ours = prefabFile();
    ours += ".tmp";
    auto theirs = folder / "prefabs" / "notes.json.tmp";
    spill(ours, "half");
    spill(theirs, "mine");
    project().sweep();
    CHECK_FALSE(files::exists(ours));
    CHECK(files::exists(theirs));
}

TEST_CASE_FIXTURE(Shelf, "a project with a sound prefab and its instance has no problems") {
    keep(lampPrefab());
    put(instance(first, dim));
    put(object(shelf, "Shelf", first));
    CHECK(problems() == Lines{});
    CHECK(gathered() == std::vector<Id>{first, shelf});
}

TEST_CASE_FIXTURE(Shelf, "an instance of a prefab that is missing is reported by validate") {
    put(instance(first));
    put(object(shelf, "Shelf", first));
    auto found = orrery::validate(project(), schema, migrations);
    REQUIRE(found.size() == 2);
    CHECK(found[0].code == "notFound");
    CHECK(found[0].path == "prefab");
    CHECK(found[1].path == "parent");
    CHECK(gathered() == std::vector<Id>{});
}

TEST_CASE_FIXTURE(Shelf, "each fault of a prefab's file is reported, and its instance says the file is broken") {
    spill(prefabFile(), R"({"id": "p_4n8t1v6w2y5z", "name": 1, "objects": {}, "root": "e_7f3k2m9q4d1x", "v": 1})");
    put(instance(first));
    CHECK(problems() == Lines{"prefabs/p_4n8t1v6w2y5z.json mismatch name", "prefabs/p_4n8t1v6w2y5z.json notFound root",
                              "prefabs/p_4n8t1v6w2y5z.json invalid ", at(first) + " invalid prefab"});
    CHECK(gathered() == std::vector<Id>{});
}

TEST_CASE_FIXTURE(Shelf, "a prefab's file that isn't canonical is reported and still used") {
    auto text = orrery::writePrefab(lampPrefab());
    spill(prefabFile(), text + "\n");
    put(instance(first));
    CHECK(problems() == Lines{"prefabs/p_4n8t1v6w2y5z.json invalid "});
    CHECK(gathered() == std::vector<Id>{first});
}

TEST_CASE_FIXTURE(Shelf, "an instance that says what its prefab has no place for is reported and left out") {
    keep(lampPrefab());
    auto wrong = instance(first, R"({"e_2b8d1x0c9k3m": {"light": {"lumens": 1.0}}, "e_7f3k2m9q4d1x": {"light": {"lumens": 1.0}}})");
    wrong.components["transform"] = Json::Map();
    put(wrong);
    CHECK(problems() == Lines{at(first) + " invalid transform", at(first) + " notFound overrides.e_2b8d1x0c9k3m",
                              at(first) + " notFound overrides.e_7f3k2m9q4d1x.light"});
    CHECK(gathered() == std::vector<Id>{});
}

TEST_CASE_FIXTURE(Shelf, "an override that repeats the prefab's value is reported, and the instance still loads") {
    keep(lampPrefab());
    put(instance(first, R"({"e_3c5g7j9m1p2r": {"light": {"lumens": 800.0}}})"));
    CHECK(problems() == Lines{at(first) + " invalid overrides.e_3c5g7j9m1p2r.light.lumens"});
    CHECK(gathered() == std::vector<Id>{first});
}

TEST_CASE_FIXTURE(Shelf, "an instance whose derived ID has a file of its own is taken") {
    keep(lampPrefab());
    put(instance(first));
    put(object(orrery::derive(first, bulb), "Squatter"));
    CHECK(problems() == Lines{at(first) + " taken id"});
    CHECK(gathered() == std::vector<Id>{orrery::derive(first, bulb)});
}

TEST_CASE_FIXTURE(Shelf, "an object under an inner object is told what it's under") {
    keep(lampPrefab());
    put(instance(first));
    put(object(shelf, "Moth", orrery::derive(first, bulb)));
    auto found = orrery::validate(project(), schema, migrations);
    REQUIRE(found.size() == 1);
    CHECK(found[0].code == "invalid");
    CHECK(found[0].path == "parent");
    CHECK(found[0].detail.find("prefab") != std::string::npos);
    CHECK(gathered() == std::vector<Id>{first});
}

TEST_CASE_FIXTURE(Shelf, "the depth check counts the levels an instance's prefab adds") {
    keep(chain(99));
    put(object(shelf, "Shelf"));
    put(instance(first, "{}", shelf));
    CHECK(problems() == Lines{});
    put(object(second, "Rung", shelf));
    put(instance(first, "{}", second));
    CHECK(problems() == Lines{at(first) + " range parent"});
    CHECK(gathered() == std::vector<Id>{shelf, second});
}

TEST_CASE_FIXTURE(Shelf, "a derived ID that another scene has is taken on both files") {
    keep(lampPrefab());
    addScene(attic);
    put(instance(first));
    put(object(orrery::derive(first, bulb), "Squatter"), attic);
    CHECK(problems() == Lines{at(first) + " taken id", at(orrery::derive(first, bulb), attic) + " taken id"});
}

TEST_CASE_FIXTURE(Shelf, "setting a value on an instance's inner object is saved as an override in the instance's file") {
    keep(lampPrefab());
    put(instance(first));
    auto hub = std::move(orrery::Hub::open(folder, schema, migrations).value());
    const auto inner = orrery::derive(first, bulb);
    Json params = Json::Map{{"id", inner.text()}, {"path", "light.lumens"}, {"value", 300}};
    REQUIRE(hub->run({"object.set", params, "remy"}).ok());
    CHECK(slurp(project().file(scene, first)) == orrery::writeObject(instance(first, dim)));
    CHECK_FALSE(files::exists(project().file(scene, inner)));
    orrery::World reloaded(schema);
    for (const auto& record : orrery::gather(project(), scene, schema, migrations).records)
        REQUIRE(orrery::put(reloaded, record, orrery::readPrefabs(project(), schema, migrations)).ok());
    CHECK(orrery::hash(reloaded) == hub->hash(scene));
}

TEST_CASE_FIXTURE(Shelf, "an inner object of an instance can't be deleted by itself") {
    keep(lampPrefab());
    put(instance(first));
    auto hub = std::move(orrery::Hub::open(folder, schema, migrations).value());
    Json params = Json::Map{{"id", orrery::derive(first, bulb).text()}};
    auto refusal = hub->run({"object.delete", params, "remy"});
    REQUIRE_FALSE(refusal.ok());
    CHECK(refusal.error().code == "invalid");
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Shelf, "a file that prefab.create erased is reported when it comes back") {
    put(object(root, "Lamp"));
    put(object(bulb, "Bulb", root));
    const auto file = project().file(scene, bulb);
    const auto text = slurp(file);
    auto hub = std::move(orrery::Hub::open(folder, schema, migrations).value());
    REQUIRE(hub->run({"prefab.create", Json::Map{{"from", root.text()}}, "remy"}).ok());
    REQUIRE_FALSE(files::exists(file));
    CHECK(problems() == Lines{});

    spill(file, text);

    CHECK(problems() == Lines{at(bulb) + " invalid "});
}

TEST_CASE_FIXTURE(Shelf, "a prefab.create that can't save its instance leaves the children's files") {
    put(object(root, "Lamp"));
    put(object(bulb, "Bulb", root)); // its ID is lower than the top object's
    const auto file = project().file(scene, bulb);
    const auto text = slurp(file);
    auto hub = std::move(orrery::Hub::open(folder, schema, migrations).value());

    // A file put back needs its .tmp, so one that was erased stays erased, as after a kill.
    auto blocked = file;
    blocked += ".tmp";
    files::create_directories(blocked);
    auto held = project().file(scene, root);
    held += ".tmp";
    spill(held, "");
    {
        Pin hold(held);
        CHECK_FALSE(hub->run({"prefab.create", Json::Map{{"from", root.text()}}, "remy"}).ok());
    }

    CHECK(files::exists(file));
    CHECK(slurp(file) == text);
}

TEST_CASE_FIXTURE(Shelf, "an undone prefab.create keeps its instance until every child is back") {
    put(object(root, "Lamp"));
    put(object(tall, "Shade", root)); // its ID is higher than the top object's
    auto hub = std::move(orrery::Hub::open(folder, schema, migrations).value());
    REQUIRE(hub->run({"prefab.create", Json::Map{{"from", root.text()}}, "remy"}).ok());

    // Set back, so that a write a moment later can't look like the same time.
    const auto top = project().file(scene, root);
    files::last_write_time(top, files::last_write_time(top) - std::chrono::hours(1));
    const auto written = files::last_write_time(top);
    auto blocked = project().file(scene, tall);
    blocked += ".tmp";
    files::create_directories(blocked);

    CHECK_FALSE(hub->run({"undo", Json::Map(), "remy"}).ok());
    CHECK(files::last_write_time(top) == written);

    files::remove(blocked);
    CHECK(hub->run({"undo", Json::Map(), "remy"}).ok());
}

TEST_CASE_FIXTURE(Shelf, "prefab.create, undo and redo stay whole with children either side") {
    put(object(root, "Lamp"));
    put(object(bulb, "Bulb", root));
    put(object(tall, "Shade", root));
    auto hub = std::move(orrery::Hub::open(folder, schema, migrations).value());
    const auto before = hub->hash(scene);

    REQUIRE(hub->run({"prefab.create", Json::Map{{"from", root.text()}}, "remy"}).ok());
    const auto made = hub->hash(scene);
    CHECK(problems() == Lines{});

    REQUIRE(hub->run({"undo", Json::Map(), "remy"}).ok());
    CHECK(hub->hash(scene) == before);
    CHECK(problems() == Lines{});

    REQUIRE(hub->run({"redo", Json::Map(), "remy"}).ok());
    CHECK(hub->hash(scene) == made);
    CHECK(problems() == Lines{});
}

TEST_CASE_FIXTURE(Shelf, "migrating brings a prefab's file up to date") {
    keep(lampPrefab());
    migrations.add("prefab", 1, [](Json&) {});
    auto opened = project();
    CHECK(orrery::migrate(opened, schema, migrations).value() == 1);
    CHECK(slurp(prefabFile()).find("\"v\": 2") != std::string::npos);

    spill(prefabFile(), "{\"v\": 2}");
    CHECK_FALSE(orrery::migrate(opened, schema, migrations).ok());
}
