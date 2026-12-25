#include "project/validate.h"
#include "core/platform.h"
#include "describe/builtin.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <map>
#include <share.h>
#include <string>
#include <thread>
#include <vector>

using orrery::Id;
using orrery::Json;
using orrery::Problem;
using orrery::Project;
using orrery::Record;
namespace files = std::filesystem;

static std::string contents(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

static void spill(const files::path& file, const std::string& text) {
    files::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// Every file under a folder with its bytes and when it was last written.
static std::map<files::path, std::pair<std::string, files::file_time_type>> snapshot(const files::path& root) {
    std::map<files::path, std::pair<std::string, files::file_time_type>> found;
    for (const auto& entry : files::recursive_directory_iterator(root))
        if (entry.is_regular_file()) found[entry.path()] = {contents(entry.path()), entry.last_write_time()};
    return found;
}

// Each problem as one line, without its detail.
static std::vector<std::string> brief(const std::vector<Problem>& problems) {
    std::vector<std::string> lines;
    for (const auto& problem : problems) lines.push_back(problem.file + " " + problem.code + " " + problem.path);
    return lines;
}

static std::vector<std::string> whole(const std::vector<Problem>& problems) {
    std::vector<std::string> lines;
    for (const auto& problem : problems)
        lines.push_back(problem.file + " " + std::to_string(problem.line) + " " + problem.code + " " + problem.path + " " + problem.detail);
    return lines;
}

using Lines = std::vector<std::string>;

static const Id room = Id::parse("e_1r00m0000000").value(), lamp = Id::parse("e_2amp00000000").value(),
                door = Id::parse("e_3d00r0000000").value(), spare = Id::parse("e_4spare000000").value(),
                scene = Id::parse("s_1h0vse000000").value(), attic = Id::parse("s_2att1c000000").value();

// A project with one scene: a room, with a lamp and a door under it.
struct House {
    files::path folder = files::temp_directory_path() / ("orrery validate " + std::to_string(orrery::platform::pid()));
    orrery::Schema schema;
    orrery::Migrations migrations;

    House() {
        orrery::builtin(schema);
        files::remove_all(folder);
        REQUIRE(Project::create(folder, "Test", migrations).ok());
        addScene(scene);
        put(record(room, "Room"));
        put(record(lamp, "Lamp", room));
        put(record(door, "Door", room));
    }
    ~House() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    static Record record(Id id, const std::string& name, Id parent = {}) {
        Record made;
        made.id = id;
        made.name = name;
        made.parent = parent;
        return made;
    }

    Project project() const { return Project::open(folder).value(); }
    files::path file(Id object, Id in = scene) const { return project().file(in, object); }
    static std::string at(Id object, Id in = scene) { return "scenes/" + in.text() + "/objects/" + object.text() + ".json"; }
    void put(const Record& record, Id in = scene) { spill(file(record.id, in), orrery::writeObject(record)); }

    void addScene(Id id) {
        spill(folder / "scenes" / id.text() / "scene.json", "{\n  \"id\": \"" + id.text() + "\",\n  \"name\": \"House\",\n  \"v\": 1\n}\n");
    }

    std::vector<Problem> problems() const { return orrery::validate(project(), schema, migrations); }
    orrery::Loaded loaded() const { return orrery::gather(project(), scene, schema, migrations); }

    Lines names() const {
        Lines found;
        for (const auto& record : loaded().records) found.push_back(record.name);
        return found;
    }
};

TEST_CASE_FIXTURE(House, "a clean project has no problems") {
    CHECK(brief(problems()) == Lines{});
    CHECK(loaded().problems.empty());
    CHECK(names() == Lines{"Room", "Lamp", "Door"});
}

TEST_CASE_FIXTURE(House, "an object whose parent was deleted in a merge is reported") {
    files::remove(file(room));
    CHECK(brief(problems()) == Lines{at(lamp) + " notFound parent", at(door) + " notFound parent"});
    CHECK(names() == Lines{});
}

TEST_CASE_FIXTURE(House, "two objects that are each other's parent are both a cycle") {
    put(record(lamp, "Lamp", door));
    put(record(door, "Door", lamp));
    put(record(spare, "Spare", lamp));
    CHECK(brief(problems()) == Lines{at(lamp) + " cycle parent", at(door) + " cycle parent", at(spare) + " invalid parent"});
    CHECK(names() == Lines{"Room"});
}

TEST_CASE_FIXTURE(House, "an object that is its own parent is a cycle") {
    put(record(lamp, "Lamp", lamp));
    CHECK(brief(problems()) == Lines{at(lamp) + " cycle parent"});
}

TEST_CASE_FIXTURE(House, "a copy under another name is invalid and taken, and the original stays") {
    files::copy_file(file(lamp), file(spare));
    auto found = problems();
    REQUIRE(brief(found) == Lines{at(spare) + " invalid id", at(spare) + " taken id"});
    CHECK(found[1].detail.find(at(lamp)) != std::string::npos);
    CHECK(names() == Lines{"Room", "Lamp", "Door"});
}

TEST_CASE_FIXTURE(House, "the rightly named file is the one kept, even when the copy comes first") {
    auto first = Id::parse("e_0spare000000").value();
    files::copy_file(file(room), file(first));
    CHECK(brief(problems()) == Lines{at(first) + " invalid id", at(first) + " taken id"});
    CHECK(names() == Lines{"Room", "Lamp", "Door"});
}

TEST_CASE_FIXTURE(House, "a misnamed object is left out, and so is what is under it") {
    files::rename(file(room), file(spare));
    auto found = problems();
    REQUIRE(brief(found) == Lines{at(lamp) + " invalid parent", at(door) + " invalid parent", at(spare) + " invalid id"});
    CHECK(found[0].detail.find("fixed first") != std::string::npos);
    CHECK(names() == Lines{});
}

TEST_CASE_FIXTURE(House, "a file not named by any ID is invalid") {
    spill(folder / "scenes" / scene.text() / "objects" / "notes.json", orrery::writeObject(record(spare, "Spare")));
    CHECK(brief(problems()) == Lines{"scenes/" + scene.text() + "/objects/notes.json invalid id"});
}

TEST_CASE_FIXTURE(House, "a file with its keys out of order is not canonical, kept and left alone") {
    spill(file(lamp),
          "{\n  \"name\": \"Lamp\",\n  \"id\": \"" + lamp.text() + "\",\n  \"parent\": \"" + room.text() + "\",\n  \"v\": 1\n}\n");
    auto before = snapshot(folder);
    auto found = problems();
    REQUIRE(brief(found) == Lines{at(lamp) + " invalid "});
    CHECK(found[0].detail == "not canonical");
    CHECK(names() == Lines{"Room", "Lamp", "Door"});
    CHECK(snapshot(folder) == before);
}

TEST_CASE_FIXTURE(House, "a default left in a file is not canonical") {
    spill(file(room),
          "{\n  \"id\": \"" + room.text() + "\",\n  \"light\": {\n    \"kind\": \"point\"\n  },\n  \"name\": \"Room\",\n  \"v\": 1\n}\n");
    REQUIRE(brief(problems()) == Lines{at(room) + " invalid "});
    CHECK(problems()[0].detail == "not canonical");
}

TEST_CASE_FIXTURE(House, "gathering a scene with one broken file still loads the others") {
    spill(file(door), "{ not json");
    auto found = loaded();
    CHECK(found.records.size() == 2);
    REQUIRE(found.problems.size() == 1);
    CHECK(found.problems[0].line == 1);
    CHECK(found.problems[0].code == "invalid");
}

TEST_CASE_FIXTURE(House, "a conflict marker left by a merge is reported with its line") {
    spill(file(door), "{\n  \"id\": \"" + door.text() + "\",\n<<<<<<< HEAD\n  \"name\": \"Door\",\n");
    auto found = problems();
    REQUIRE(found.size() == 1);
    CHECK(found[0].line == 3);
    CHECK_FALSE(found[0].detail.starts_with("line "));
}

TEST_CASE_FIXTURE(House, "two bad values in one file are both reported, with what was wanted and given") {
    spill(file(door),
          "{\n  \"id\": \"" + door.text() +
              "\",\n  \"light\": {\n    \"kind\": \"lamp\",\n    \"lumens\": -1.0\n  },\n  \"name\": \"Door\",\n  \"v\": 1\n}\n");
    auto found = problems();
    REQUIRE(brief(found) == Lines{at(door) + " mismatch light.kind", at(door) + " range light.lumens"});
    CHECK(found[0].line == 0);
    CHECK(found[0].detail.ends_with("Expected point, spot or sun. Got \"lamp\"."));
    CHECK(found[1].detail.ends_with("Expected at least 0.0. Got -1.0."));
}

TEST_CASE_FIXTURE(House, "a bad value and a missing parent in one file are both found in one run") {
    files::remove(file(room));
    files::remove(file(door));
    spill(file(lamp), "{\n  \"id\": \"" + lamp.text() + "\",\n  \"name\": 1,\n  \"parent\": \"" + room.text() + "\",\n  \"v\": 1\n}\n");
    CHECK(brief(problems()) == Lines{at(lamp) + " mismatch name", at(lamp) + " notFound parent"});
}

TEST_CASE_FIXTURE(House, "an object more than 100 levels deep is out of range, and so is all below") {
    // The room is at level 1, so these run from 2 to 103.
    auto random = orrery::Random(7);
    std::vector<Id> chain{room};
    for (int level = 2; level <= 103; level++) {
        chain.push_back(Id::make(Id::Kind::object, random));
        put(record(chain.back(), "Link", chain[chain.size() - 2]));
    }

    auto found = problems();
    Lines want;
    for (size_t level = 101; level <= 103; level++) want.push_back(at(chain[level - 1]) + " range parent");
    std::ranges::sort(want);
    CHECK(brief(found) == want);
    CHECK(loaded().records.size() == 102);
}

TEST_CASE_FIXTURE(House, "one object ID in two scenes is taken on both files, each naming the other") {
    addScene(attic);
    put(record(lamp, "Lamp"), attic);
    auto found = problems();
    REQUIRE(brief(found) == Lines{at(lamp) + " taken id", at(lamp, attic) + " taken id"});
    CHECK(found[0].detail.find(at(lamp, attic)) != std::string::npos);
    CHECK(found[1].detail.find(at(lamp)) != std::string::npos);
}

TEST_CASE_FIXTURE(House, "project, scene and settings files are each checked") {
    auto sceneAt = "scenes/" + scene.text() + "/scene.json";
    auto head = "{\n  \"id\": \"" + scene.text() + "\",\n";
    struct Case {
        std::string file, text;
        Lines want;
    };
    const Case cases[] = {
        {"project.json", "{ not json", {"invalid "}},
        {"project.json", "{\n  \"name\": \"Test\",\n  \"v\": 9\n}\n", {"invalid v"}},
        {"project.json", "{\"v\": 1, \"name\": \"Test\"}", {"invalid "}},
        {"project.json", "{\n  \"v\": 1\n}\n", {"invalid name"}},
        {"project.json", "{\n  \"name\": 4,\n  \"v\": 1\n}\n", {"mismatch name"}},
        {sceneAt, "[", {"invalid "}},
        {sceneAt, head + "  \"name\": \"House\"\n}\n", {"invalid v"}},
        {sceneAt, "{\n  \"v\": 1\n}\n", {"invalid id", "invalid name"}},
        {sceneAt, "{\n  \"id\": 1,\n  \"name\": [],\n  \"v\": 1\n}\n", {"mismatch id", "mismatch name"}},
        {sceneAt, "{\n  \"id\": \"" + attic.text() + "\",\n  \"name\": \"House\",\n  \"v\": 1\n}\n", {"invalid id"}},
        {sceneAt, head + " \"name\": \"House\", \"v\": 1}", {"invalid "}},
        {"settings/simulation.json", "{", {"invalid "}},
        {"settings/simulation.json", "[1]", {"mismatch ", "invalid "}},
        {"settings/simulation.json", "{\n  \"v\": 2\n}\n", {"invalid v"}},
        {"settings/simulation.json", "{\"v\": 1}", {"invalid "}},
        {"settings/simulation.json", "{\n  \"tickRate\": \"fast\",\n  \"v\": 1\n}\n", {"mismatch tickRate"}},
        {"settings/simulation.json", "{\n  \"tickRate\": 30.0,\n  \"v\": 1\n}\n", {"mismatch tickRate"}},
        {"settings/simulation.json", "{\n  \"tickRate\": 0,\n  \"v\": 1\n}\n", {"range tickRate"}},
        {"settings/simulation.json", "{\n  \"tickRate\": -5,\n  \"v\": 1\n}\n", {"range tickRate"}},
        {"settings/simulation.json", "{\n  \"tickRate\": 1001,\n  \"v\": 1\n}\n", {"range tickRate"}},
        {"settings/simulation.json", "{\n  \"seed\": -7,\n  \"tickRate\": 1,\n  \"v\": 1\n}\n", {}},
        {"settings/simulation.json", "{\n  \"tickRate\": 1000,\n  \"v\": 1\n}\n", {}},
        {"settings/simulation.json", "{\n  \"speed\": 2,\n  \"v\": 1\n}\n", {"unknown speed"}},
        {"settings/mine.json", "{\n  \"speed\": \"any\",\n  \"v\": 1\n}\n", {}},
        {"settings/mine.json", "{ \"v\": 1 }", {"invalid "}},
        {"settings/mine.json", "{}\n", {"invalid v"}},
    };
    for (const auto& each : cases) {
        CAPTURE(each.file);
        CAPTURE(each.text);
        auto target = folder / each.file;
        bool was = files::exists(target);
        auto before = contents(target);
        spill(target, each.text);

        Lines want;
        for (const auto& fault : each.want) want.push_back(each.file + " " + fault);
        CHECK(brief(problems()) == want);

        if (was)
            spill(target, before);
        else
            files::remove(target);
    }
}

TEST_CASE_FIXTURE(House, "a tickRate of 0 is told the least it can be") {
    spill(folder / "settings/simulation.json", "{\n  \"tickRate\": 0,\n  \"v\": 1\n}\n");
    auto found = problems();
    REQUIRE(brief(found) == Lines{"settings/simulation.json range tickRate"});
    CHECK(found[0].detail == "That's outside what this field allows. Expected at least 1. Got 0.");
}

TEST_CASE_FIXTURE(House, "a refused value is a problem of its topic's settings") {
    spill(folder / "settings/simulation.json", "{\n  \"tickRate\": 0,\n  \"v\": 1\n}\n");

    auto found = orrery::checkSettings(project(), "simulation", migrations);

    CHECK(brief(found) == Lines{"settings/simulation.json range tickRate"});
}

TEST_CASE_FIXTURE(House, "a topic with no settings file has no problems") {
    files::remove(folder / "settings/simulation.json");

    CHECK(brief(orrery::checkSettings(project(), "simulation", migrations)) == Lines{});
}

TEST_CASE_FIXTURE(House, "a scene folder with no scene.json is reported, and its objects are still checked") {
    put(record(spare, "Spare", lamp), attic);
    CHECK(brief(problems()) == Lines{at(spare, attic) + " notFound parent", "scenes/" + attic.text() + "/scene.json notFound "});

    auto gathered = orrery::gather(project(), attic, schema, migrations);
    CHECK(brief(gathered.problems) == brief(problems()));
}

TEST_CASE_FIXTURE(House, "a folder with a scene.json and no scene ID for a name is invalid") {
    spill(folder / "scenes/drafts/scene.json", "{}");
    files::create_directories(folder / "scenes/empty");
    CHECK(brief(problems()) == Lines{"scenes/drafts invalid "});
}

TEST_CASE_FIXTURE(House, "a folder that can't be listed is busy") {
    auto settings = folder / "settings";
    files::remove_all(settings);
    spill(settings, "a file where the folder goes");
    CHECK(brief(problems()) == Lines{"settings busy "});

    files::remove(settings);
    auto objects = folder / "scenes" / scene.text() / "objects";
    files::remove_all(objects);
    spill(objects, "");
    CHECK(brief(problems()) == Lines{"scenes/" + scene.text() + "/objects busy "});
    CHECK(brief(loaded().problems) == Lines{"scenes/" + scene.text() + "/objects busy "});

    files::remove_all(folder / "scenes");
    spill(folder / "scenes", "");
    CHECK(brief(problems()) == Lines{"scenes busy "});
}

TEST_CASE_FIXTURE(House, "a file that can't be opened is busy, and what is under it is left out") {
    auto held = _wfsopen(file(room).c_str(), L"rb", _SH_DENYRW);
    REQUIRE(held);
    auto found = problems();
    auto left = names();
    fclose(held);
    CHECK(brief(found) == Lines{at(room) + " busy ", at(lamp) + " invalid parent", at(door) + " invalid parent"});
    CHECK(left == Lines{});
}

TEST_CASE_FIXTURE(House, "an object erased while its scene is gathered is no problem") {
    auto random = orrery::Random(9);
    std::vector<Id> saved;
    for (int number = 0; number < 400; number++) {
        saved.push_back(Id::make(Id::Kind::object, random));
        put(record(saved.back(), "Lamp"));
    }
    auto opened = project();
    std::atomic<bool> done = false;
    std::jthread eraser([&] {
        for (auto each : saved) opened.erase(scene, each);
        done = true;
    });
    // A loaded machine can leave a file busy for longer than the wait, which is a different thing from this.
    Lines seen;
    while (!done)
        for (const auto& problem : loaded().problems)
            if (problem.code != "busy") seen.push_back(problem.file + " " + problem.code);
    CHECK(seen == Lines{});
}

// One of every fault, across two scenes.
static void wreck(House& house) {
    spill(house.folder / "project.json", "{\"v\": 1}");
    spill(house.folder / "settings/simulation.json", "{\"tickRate\": \"fast\", \"v\": 1}");
    spill(house.folder / "scenes/drafts/scene.json", "{}");
    spill(house.folder / "scenes/s_3n0f11e00000/objects/e_4spare000000.json", "{");
    spill(house.folder / "scenes/s_3n0f11e00000/objects/e_5spare000000.json", "<<<<<<< HEAD\n");
    house.addScene(attic);
    house.put(House::record(lamp, "Lamp"), attic);
    house.put(House::record(door, "Door", door), attic);
    spill(house.file(spare), orrery::writeObject(House::record(lamp, "Lamp", room)));
    spill(house.file(room), "{\"id\": \"" + room.text() + "\", \"light\": {\"mass\": 1}, \"name\": 2, \"v\": 1}");
    auto random = orrery::Random(13);
    Id above = door;
    for (int number = 0; number < 130; number++) {
        auto next = Id::make(Id::Kind::object, random);
        house.put(House::record(next, "Link", above));
        above = next;
    }
}

TEST_CASE_FIXTURE(House, "a project full of faults has the same problems in the same order every run") {
    wreck(*this);
    auto first = whole(problems());
    CHECK(first.size() > 20);
    for (int attempt = 0; attempt < 30; attempt++) REQUIRE(whole(problems()) == first);

    auto found = problems();
    CHECK(std::ranges::is_sorted(found, {}, &Problem::file));
}

TEST_CASE_FIXTURE(House, "validating a project full of faults leaves every byte and write time") {
    wreck(*this);
    auto before = snapshot(folder);
    problems();
    loaded();
    CHECK(snapshot(folder) == before);
}

// A step for each kind, each of them adding or renaming something so that a second run of it would show.
static void newer(orrery::Migrations& migrations) {
    migrations.add("object", 0, [](Json& file) {
        if (!file.has("label")) return;
        file["name"] = file["label"];
        file.erase("label");
    });
    for (auto kind : {"object", "scene", "settings", "project"}) migrations.add(kind, 1, [](Json&) {});
}

TEST_CASE_FIXTURE(House, "an old file is not a fault, and an old file laid out badly is not canonical") {
    newer(migrations);
    CHECK(brief(problems()) == Lines{});

    spill(file(lamp), "{\"v\": 1, \"id\": \"" + lamp.text() + "\", \"name\": \"Lamp\"}");
    REQUIRE(brief(problems()) == Lines{at(lamp) + " invalid "});
    CHECK(problems()[0].detail == "not canonical");
}

TEST_CASE_FIXTURE(House, "migrating rewrites only the files that are behind, and no problems are left") {
    migrations.add("object", 0, [](Json& file) {
        file["name"] = file["label"];
        file.erase("label");
    });
    spill(file(lamp),
          "{\n  \"id\": \"" + lamp.text() + "\",\n  \"label\": \"Lamp\",\n  \"parent\": \"" + room.text() + "\",\n  \"v\": 0\n}\n");
    auto before = snapshot(folder);
    auto opened = project();
    CHECK(orrery::migrate(opened, schema, migrations).value() == 1);
    CHECK(contents(file(lamp)) == orrery::writeObject(record(lamp, "Lamp", room)));
    CHECK(brief(problems()) == Lines{});

    auto after = snapshot(folder);
    after[file(lamp)] = before[file(lamp)];
    CHECK(after == before);
}

TEST_CASE_FIXTURE(House, "migrating brings scenes, settings and project.json up to date too") {
    newer(migrations);
    auto opened = project();
    // Three objects, a scene, a settings file and project.json.
    CHECK(orrery::migrate(opened, schema, migrations).value() == 6);
    for (const auto& [path, held] : snapshot(folder))
        if (path.extension() == ".json") CHECK(held.first.find("\"v\": 2") != std::string::npos);
    CHECK(brief(problems()) == Lines{});
    CHECK(orrery::migrate(opened, schema, migrations).value() == 0);
}

TEST_CASE_FIXTURE(House, "a missing parent or a file that isn't canonical doesn't stop a migration") {
    newer(migrations);
    files::remove(file(room));
    spill(file(lamp), "{\"v\": 1, \"parent\": \"" + room.text() + "\", \"name\": \"Lamp\", \"id\": \"" + lamp.text() + "\"}");
    spill(folder / "scenes" / attic.text() / "objects/notes.txt", "mine");
    auto opened = project();
    CHECK(orrery::migrate(opened, schema, migrations).value() == 5);
}

TEST_CASE_FIXTURE(House, "a file that can't be read or lifted stops a migration with nothing written") {
    newer(migrations);
    addScene(attic);
    struct Case {
        files::path file;
        std::string text, code, detail;
    };
    const Case cases[] = {
        {file(door), "{ not json", "invalid", "line 1: "},
        {file(door), "{\"id\": \"" + door.text() + "\", \"name\": 3, \"v\": 1}", "mismatch", "name: "},
        {folder / "scenes" / attic.text() / "scene.json", "{\"v\": 9}", "invalid", "v: "},
        {folder / "settings/simulation.json", "[1]", "mismatch", ""},
    };
    for (const auto& each : cases) {
        CAPTURE(each.text);
        auto good = contents(each.file);
        spill(each.file, each.text);
        auto before = snapshot(folder);
        auto opened = project();
        auto outcome = orrery::migrate(opened, schema, migrations);
        REQUIRE_FALSE(outcome.ok());
        CHECK(outcome.error().code == each.code);
        CHECK(outcome.error().path == orrery::platform::spell(files::relative(each.file, folder).generic_wstring()));
        CHECK(outcome.error().detail.starts_with(each.detail));
        CHECK(snapshot(folder) == before);
        spill(each.file, good);
    }

    auto held = _wfsopen(file(door).c_str(), L"rb", _SH_DENYRW);
    REQUIRE(held);
    auto opened = project();
    auto outcome = orrery::migrate(opened, schema, migrations);
    fclose(held);
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "busy");
    CHECK(contents(file(room)).find("\"v\": 1") != std::string::npos);
}

TEST_CASE("the sample project has no problems and its objects are rewritten byte for byte") {
    auto sample = files::path(__FILE__).parent_path().parent_path().parent_path() / "samples" / "minimal";
    orrery::Schema schema;
    orrery::builtin(schema);
    orrery::Migrations migrations;
    CHECK(whole(orrery::validate(Project::open(sample).value(), schema, migrations)) == Lines{});

    int objects = 0;
    for (const auto& entry : files::recursive_directory_iterator(sample / "scenes")) {
        if (entry.path().parent_path().filename() != "objects") continue;
        CAPTURE(entry.path().filename().string());
        auto file = contents(entry.path());
        CHECK(orrery::writeObject(orrery::readObject(file, schema, migrations).value()) == file);
        objects++;
    }
    CHECK(objects == 3);
}
