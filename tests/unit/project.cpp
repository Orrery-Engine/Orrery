#include "project/project.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "project/validate.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <share.h>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using orrery::Asset;
using orrery::Id;
using orrery::Project;
using orrery::Record;
namespace files = std::filesystem;

static std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

static void spill(const files::path& file, const std::string& text) {
    files::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

static files::path temporary(files::path file) {
    file += ".tmp";
    return file;
}

static Id id(const char* text) { return Id::parse(text).value(); }

static Record record(const char* identity, const char* name) {
    Record made;
    made.id = id(identity);
    made.name = name;
    return made;
}

// Every file under a folder with its bytes.
static std::map<files::path, std::string> snapshot(const files::path& root) {
    std::map<files::path, std::string> found;
    for (const auto& entry : files::recursive_directory_iterator(root))
        found[entry.path()] = entry.is_regular_file() ? slurp(entry.path()) : "";
    return found;
}

// Holds a file so that nothing else can open or delete it.
struct Hold {
    FILE* held;
    explicit Hold(const files::path& file) : held(_wfsopen(file.c_str(), L"rb", _SH_DENYRW)) { REQUIRE(held); }
    ~Hold() { fclose(held); }
};

// How long the engine says it tries a busy file for before it refuses, in seconds. It's patience in project.cpp.
constexpr double patience = 0.05;

// Lets go of a file a moment after taking it, as a reader or a virus scanner does, and notes when it had.
static std::jthread briefly(const files::path& file, double& letGo) {
    return std::jthread([held = std::make_unique<Hold>(file), &letGo]() mutable {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        held.reset();
        letGo = orrery::platform::now();
    });
}

// Whether something gets through although the file is held as it starts. A loaded machine can be slow to wake the thread
// that lets go, and a refusal is then true, so the file is taken again. False as soon as a refusal isn't true.
template <class Attempt> static bool outlasts(const files::path& file, const Attempt& attempt) {
    while (true) {
        double letGo = 0;
        auto holder = briefly(file, letGo);

        double start = orrery::platform::now();
        auto outcome = attempt();
        holder.join();

        if (outcome.ok()) {
            return true;
        }

        if (outcome.error().code != "busy" || letGo - start < patience) {
            return false;
        }
    }
}

struct Folders {
    files::path folder = files::temp_directory_path() / ("orrery project " + std::to_string(orrery::platform::pid()));
    orrery::Schema schema;
    orrery::Migrations migrations;

    Folders() {
        orrery::builtin(schema);
        files::remove_all(folder);
    }
    ~Folders() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    // A project with one scene and one lamp in it.
    std::pair<Project, Id> lit(const files::path& root) {
        auto project = Project::create(root, "Test", migrations).value();
        auto scene = project.addScene("House", migrations).value();
        REQUIRE(project.save(scene, record("e_7f3k2m9q4d1x", "Lamp")).ok());
        return {project, scene};
    }
};

template <class T> static void refused(const orrery::Result<T>& outcome, const std::string& code, const std::string& path) {
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == code);
    CHECK(outcome.error().path == path);
    CHECK_FALSE(outcome.error().detail.empty());
}

TEST_CASE_FIXTURE(Folders, "a new project has the settings, the ignore rule and the line-ending rule") {
    auto project = Project::create(folder, "Low Water", migrations).value();
    CHECK(slurp(folder / "project.json") == "{\n  \"name\": \"Low Water\",\n  \"v\": 1\n}\n");
    CHECK(slurp(folder / "settings/simulation.json") == "{\n  \"seed\": 1,\n  \"tickRate\": 60,\n  \"v\": 1\n}\n");
    CHECK(slurp(folder / ".gitattributes") == "*.json text eol=lf\n*.glb binary\n*.png binary\n*.jpg binary\n*.gltf text eol=lf\n");
    CHECK(slurp(folder / ".gitignore") == ".orrery/\n");
    CHECK(project.root() == folder);
}

TEST_CASE_FIXTURE(Folders, "a project is not made over a file that is already there") {
    for (auto name : {"project.json", "settings/simulation.json", ".gitattributes", ".gitignore"}) {
        CAPTURE(name);
        files::remove_all(folder);
        spill(folder / name, "mine");
        auto before = snapshot(folder);
        refused(Project::create(folder, "Test", migrations), "taken", name);
        CHECK(snapshot(folder) == before);
    }
}

TEST_CASE_FIXTURE(Folders, "a name that isn't UTF-8 is refused and nothing is written for it") {
    refused(Project::create(folder, "\xC3", migrations), "invalid", "name");
    CHECK_FALSE(files::exists(folder));

    auto project = Project::create(folder, "Test", migrations).value();
    refused(project.addScene("\xC3", migrations), "invalid", "name");
    CHECK_FALSE(files::exists(folder / "scenes"));
}

TEST_CASE_FIXTURE(Folders, "a project that stops being made partway has no project.json") {
    // A folder in the way of a temporary file stops the write of the settings.
    files::create_directories(folder / "settings/simulation.json.tmp");
    refused(Project::create(folder, "Test", migrations), "invalid", "settings/simulation.json");
    CHECK_FALSE(files::exists(folder / "project.json"));
    refused(Project::open(folder), "notFound", "project.json");
}

TEST_CASE_FIXTURE(Folders, "an object is saved in a file named by its ID") {
    auto project = Project::create(folder, "Test", migrations).value();
    auto scene = project.addScene("House", migrations).value();
    Record lampRecord = record("e_7f3k2m9q4d1x", "Lamp");
    REQUIRE(project.save(scene, lampRecord).ok());
    CHECK(project.file(scene, lampRecord.id) == folder / "scenes" / scene.text() / "objects" / "e_7f3k2m9q4d1x.json");
    CHECK(slurp(project.file(scene, lampRecord.id)) == orrery::writeObject(lampRecord));
}

TEST_CASE_FIXTURE(Folders, "a thousand saved objects read back the same") {
    auto project = Project::create(folder, "Test", migrations).value();
    auto scene = project.addScene("House", migrations).value();
    auto random = orrery::Random(3);
    std::vector<Record> saved;
    for (int number = 0; number < 1000; number++) {
        Record made;
        made.id = Id::make(Id::Kind::object, random);
        made.name = "Lamp " + std::to_string(number);
        if (number) made.parent = saved.front().id;
        made.components["light"] = orrery::parse("{\"lumens\": " + std::to_string(number + 1000) + ".0}").value();
        REQUIRE(project.save(scene, made).ok());
        saved.push_back(made);
    }
    std::ranges::sort(saved, {}, &Record::id);

    auto back = project.read(scene, schema, migrations).value();
    REQUIRE(back.size() == saved.size());
    for (size_t each = 0; each < back.size(); each++) {
        CHECK(back[each].id == saved[each].id);
        CHECK(back[each].name == saved[each].name);
        CHECK(back[each].parent == saved[each].parent);
        CHECK(back[each].components == saved[each].components);
        CHECK(back[each].version == 1);
    }
}

TEST_CASE_FIXTURE(Folders, "a half-written file from a killed hub is removed and the old object survives") {
    auto [project, scene] = lit(folder);
    auto half = temporary(project.file(scene, id("e_7f3k2m9q4d1x")));
    spill(half, "{\"id\": \"e_7f3k");

    auto again = Project::open(folder).value();
    again.sweep();
    CHECK(again.read(scene, schema, migrations).value().size() == 1);
    CHECK_FALSE(files::exists(half));
}

TEST_CASE_FIXTURE(Folders, "opening and reading a project leave every file as it was") {
    auto [project, scene] = lit(folder);
    spill(temporary(project.file(scene, id("e_7f3k2m9q4d1x"))), "{\"id\": \"e_7f3k");
    spill(temporary(folder / "project.json"), "{");
    auto before = snapshot(folder);

    auto again = Project::open(folder).value();
    CHECK(again.scenes(migrations).size() == 1);
    CHECK(again.read(scene, schema, migrations).value().size() == 1);
    again.settings("simulation", migrations);
    CHECK(snapshot(folder) == before);
}

TEST_CASE_FIXTURE(Folders, "sweeping removes only the temporary files the project could have written") {
    auto [project, scene] = lit(folder);
    auto objects = folder / "scenes" / scene.text() / "objects";
    // A scene that was killed before its scene.json went in.
    auto unfinished = folder / "scenes" / "s_2b8d1x0c9k3m";

    std::vector<files::path> ours{folder / "project.json.tmp",
                                  folder / ".gitignore.tmp",
                                  folder / ".gitattributes.tmp",
                                  folder / "settings/simulation.json.tmp",
                                  folder / "scenes" / scene.text() / "scene.json.tmp",
                                  unfinished / "scene.json.tmp",
                                  objects / "e_2b8d1x0c9k3m.json.tmp",
                                  folder / "models/box.glb.json.tmp",
                                  folder / "models/old/LAMP.GLTF.json.tmp"};
    std::vector<files::path> theirs{folder / "models/notes.json.tmp",
                                    folder / "models/box.glb.tmp",
                                    folder / "models/box.glb.txt.tmp",
                                    folder / "notes.tmp",
                                    folder / "settings/mine.json.tmp",
                                    folder / "scenes/drafts/scene.json.tmp",
                                    objects / "notes.tmp",
                                    objects / "notes.json.tmp",
                                    objects / "s_2b8d1x0c9k3m.json.tmp",
                                    objects / "e_2b8d1x0c9k3m.txt.tmp"};
    for (const auto& file : ours) spill(file, "left");
    for (const auto& file : theirs) spill(file, "mine");

    project.sweep();
    for (const auto& file : ours) CHECK_MESSAGE(!files::exists(file), file.filename().string());
    for (const auto& file : theirs) CHECK_MESSAGE(files::exists(file), file.filename().string());
}

TEST_CASE_FIXTURE(Folders, "a temporary file that can't be removed doesn't stop the sweep or the next save") {
    auto [project, scene] = lit(folder);
    auto stuck = temporary(folder / "project.json"), after = temporary(project.file(scene, id("e_7f3k2m9q4d1x")));
    spill(stuck, "left");
    spill(after, "left");
    {
        Hold hold(stuck);
        project.sweep();
    }
    CHECK(files::exists(stuck));
    CHECK_FALSE(files::exists(after));

    spill(after, "left");
    CHECK(project.save(scene, record("e_7f3k2m9q4d1x", "Lantern")).ok());
    CHECK_FALSE(files::exists(after));
}

TEST_CASE_FIXTURE(Folders, "a save that can't write its temporary file is refused and leaves nothing in its place") {
    auto [project, scene] = lit(folder);
    auto target = project.file(scene, id("e_2b8d1x0c9k3m"));
    files::create_directories(temporary(target));
    refused(project.save(scene, record("e_2b8d1x0c9k3m", "Door")), "invalid", "scenes/" + scene.text() + "/objects/e_2b8d1x0c9k3m.json");
    CHECK_FALSE(files::exists(target));
}

TEST_CASE_FIXTURE(Folders, "a save over a file another program holds is busy and the old object stays") {
    auto [project, scene] = lit(folder);
    auto target = project.file(scene, id("e_7f3k2m9q4d1x"));
    auto before = slurp(target);
    {
        Hold hold(target);
        auto saved = project.save(scene, record("e_7f3k2m9q4d1x", "Lantern"));
        refused(saved, "busy", "scenes/" + scene.text() + "/objects/e_7f3k2m9q4d1x.json");
    }
    CHECK(slurp(target) == before);
}

TEST_CASE_FIXTURE(Folders, "a folder with no project.json doesn't open") {
    files::create_directories(folder);
    refused(Project::open(folder), "notFound", "project.json");
}

TEST_CASE_FIXTURE(Folders, "a scene whose empty objects folder Git dropped reads as empty and takes a save") {
    auto project = Project::create(folder, "Test", migrations).value();
    auto scene = project.addScene("House", migrations).value();
    CHECK(project.read(scene, schema, migrations).value().empty());
    REQUIRE(project.save(scene, record("e_7f3k2m9q4d1x", "Lamp")).ok());
    CHECK(project.read(scene, schema, migrations).value().size() == 1);
}

TEST_CASE_FIXTURE(Folders, "a scene that doesn't exist is notFound and saving into it makes nothing") {
    auto project = Project::create(folder, "Test", migrations).value();
    auto scene = id("s_2b8d1x0c9k3m");
    auto before = snapshot(folder);
    refused(project.save(scene, record("e_7f3k2m9q4d1x", "Lamp")), "notFound", "scenes/s_2b8d1x0c9k3m/scene.json");
    refused(project.read(scene, schema, migrations), "notFound", "scenes/s_2b8d1x0c9k3m/scene.json");
    CHECK(snapshot(folder) == before);
}

TEST_CASE_FIXTURE(Folders, "scenes are listed by ID, a broken one with no name") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "scenes/s_9zzzzzzzzzzz/scene.json", "{\"id\": \"s_9zzzzzzzzzzz\", \"name\": \"Cellar\", \"v\": 1}");
    spill(folder / "scenes/s_1aaaaaaaaaaa/scene.json", "{ not json");
    spill(folder / "scenes/s_2b8d1x0c9k3m/scene.json.tmp", "{}");
    spill(folder / "scenes/e_2b8d1x0c9k3m/scene.json", "{}");
    spill(folder / "scenes/drafts/scene.json", "{}");

    auto scenes = project.scenes(migrations);
    REQUIRE(scenes.size() == 2);
    CHECK(scenes[0].id == id("s_1aaaaaaaaaaa"));
    CHECK(scenes[0].name == "");
    CHECK(scenes[1].id == id("s_9zzzzzzzzzzz"));
    CHECK(scenes[1].name == "Cellar");

    auto added = project.addScene("Attic", migrations).value();
    CHECK(slurp(folder / "scenes" / added.text() / "scene.json") ==
          "{\n  \"id\": \"" + added.text() + "\",\n  \"name\": \"Attic\",\n  \"v\": 1\n}\n");
}

TEST_CASE_FIXTURE(Folders, "records come back by ID, whatever their files are called") {
    auto [project, scene] = lit(folder);
    auto objects = folder / "scenes" / scene.text() / "objects";
    spill(objects / "e_9zzzzzzzzzzz.json", orrery::writeObject(record("e_1aaaaaaaaaaa", "Door")));

    auto records = project.read(scene, schema, migrations).value();
    REQUIRE(records.size() == 2);
    CHECK(records[0].name == "Door");
    CHECK(records[1].name == "Lamp");
}

TEST_CASE_FIXTURE(Folders, "with several bad files the first by name is reported, with where in it") {
    auto [project, scene] = lit(folder);
    auto objects = folder / "scenes" / scene.text() / "objects";
    spill(objects / "e_1aaaaaaaaaaa.json", "{\"id\": \"e_1aaaaaaaaaaa\", \"light\": {\"mass\": 1}, \"name\": \"A\", \"v\": 1}");
    for (int number = 10; number < 60; number++) spill(objects / ("e_2bbbbbbbbb" + std::to_string(number) + ".json"), "{ not json");

    for (int attempt = 0; attempt < 20; attempt++) {
        auto outcome = project.read(scene, schema, migrations);
        refused(outcome, "unknown", "scenes/" + scene.text() + "/objects/e_1aaaaaaaaaaa.json");
        CHECK(outcome.error().detail.starts_with("light.mass: "));
    }
}

TEST_CASE_FIXTURE(Folders, "a file that can't be opened is busy") {
    auto [project, scene] = lit(folder);
    Hold hold(project.file(scene, id("e_7f3k2m9q4d1x")));
    refused(project.read(scene, schema, migrations), "busy", "scenes/" + scene.text() + "/objects/e_7f3k2m9q4d1x.json");
}

TEST_CASE_FIXTURE(Folders, "erasing an object twice is fine") {
    auto [project, scene] = lit(folder);
    auto lamp = id("e_7f3k2m9q4d1x");
    CHECK(project.erase(scene, lamp).ok());
    CHECK_FALSE(files::exists(project.file(scene, lamp)));
    CHECK(project.erase(scene, lamp).ok());
}

TEST_CASE_FIXTURE(Folders, "erasing a file another program holds is busy") {
    auto [project, scene] = lit(folder);
    auto lamp = id("e_7f3k2m9q4d1x");
    Hold hold(project.file(scene, lamp));
    refused(project.erase(scene, lamp), "busy", "scenes/" + scene.text() + "/objects/e_7f3k2m9q4d1x.json");
}

TEST_CASE_FIXTURE(Folders, "a read, a save and an erase wait for a file that is soon let go") {
    auto [project, scene] = lit(folder);
    auto lamp = id("e_7f3k2m9q4d1x");
    auto target = project.file(scene, lamp);
    CHECK(outlasts(target, [&] { return project.read(scene, schema, migrations); }));
    CHECK(outlasts(target, [&] { return project.save(scene, record("e_7f3k2m9q4d1x", "Lantern")); }));
    CHECK(outlasts(target, [&] { return project.erase(scene, lamp); }));
    CHECK_FALSE(files::exists(target));
}

TEST_CASE_FIXTURE(Folders, "a settings file that isn't there is not waited for") {
    auto project = Project::create(folder, "Test", migrations).value();
    files::remove(folder / "settings/simulation.json");
    auto start = orrery::platform::now();
    for (int attempt = 0; attempt < 40; attempt++) project.settings("simulation", migrations);
    // Forty waits would be two seconds.
    CHECK(orrery::platform::now() - start < 1.0);
}

TEST_CASE_FIXTURE(Folders, "an object erased while its scene is being read is left out") {
    auto [project, scene] = lit(folder);
    auto random = orrery::Random(5);
    std::vector<Id> saved;
    for (int number = 0; number < 400; number++) {
        Record made;
        made.id = Id::make(Id::Kind::object, random);
        made.name = "Lamp";
        REQUIRE(project.save(scene, made).ok());
        saved.push_back(made.id);
    }

    std::atomic<bool> done = false;
    std::jthread eraser([&] {
        for (auto each : saved) project.erase(scene, each);
        done = true;
    });
    // A loaded machine can leave a file busy for longer than the wait, which is a different thing from this.
    bool missed = false;
    while (!done) {
        auto outcome = project.read(scene, schema, migrations);
        if (!outcome.ok() && outcome.error().code != "busy") missed = true;
    }
    CHECK_FALSE(missed);
}

TEST_CASE_FIXTURE(Folders, "missing settings read as their defaults") {
    auto project = Project::create(folder, "Test", migrations).value();
    files::remove(folder / "settings/simulation.json");
    CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(60));
}

TEST_CASE_FIXTURE(Folders, "a setting the file lacks reads as its default, and so does a broken file") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "settings/simulation.json", "{\"tickRate\": 30, \"v\": 1}");
    CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(30));
    CHECK(project.settings("simulation", migrations)["seed"] == orrery::Json(1));

    for (auto broken : {"{ not json", "[1]"}) {
        spill(folder / "settings/simulation.json", broken);
        CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(60));
    }
}

TEST_CASE_FIXTURE(Folders, "a setting the engine refuses reads as its default and the others are kept") {
    auto project = Project::create(folder, "Test", migrations).value();
    struct Case {
        const char* held;
        int seed, tickRate;
    };
    const Case cases[] = {
        {R"("seed": 7, "tickRate": 0)", 7, 60},      {R"("seed": 7, "tickRate": -5)", 7, 60},   {R"("seed": 7, "tickRate": 1001)", 7, 60},
        {R"("seed": 7, "tickRate": 30.0)", 7, 60},   {R"("seed": "x", "tickRate": 30)", 1, 30}, {R"("seed": -7, "tickRate": 1)", -7, 1},
        {R"("seed": 0, "tickRate": 1000)", 0, 1000},
    };
    for (const auto& each : cases) {
        CAPTURE(each.held);
        spill(folder / "settings/simulation.json", "{" + std::string(each.held) + ", \"v\": 1}");
        auto read = project.settings("simulation", migrations);
        CHECK(read["seed"] == orrery::Json(each.seed));
        CHECK(read["tickRate"] == orrery::Json(each.tickRate));
    }
}

TEST_CASE_FIXTURE(Folders, "a project works in a folder with spaces and letters from other scripts") {
    auto root = folder / u8"Low Water é 灯 مصباح";
    auto [project, scene] = lit(root);
    auto again = Project::open(root).value();
    again.sweep();
    CHECK(again.scenes(migrations).size() == 1);
    CHECK(again.read(scene, schema, migrations).value().size() == 1);

    spill(again.file(scene, id("e_7f3k2m9q4d1x")), "{");
    refused(again.read(scene, schema, migrations), "invalid", "scenes/" + scene.text() + "/objects/e_7f3k2m9q4d1x.json");
}

TEST_CASE_FIXTURE(Folders, "a project whose root is over 260 characters works") {
    auto root = folder;
    while (root.native().size() <= 300) root /= std::string(50, 'a');
    auto [project, scene] = lit(root);
    auto again = Project::open(root).value();
    CHECK(again.scenes(migrations).size() == 1);
    CHECK(again.read(scene, schema, migrations).value().size() == 1);
}

TEST_CASE_FIXTURE(Folders, "names that aren't valid Unicode are passed over or spelled, and nothing throws") {
    auto [project, scene] = lit(folder);
    // Half of a surrogate pair, which Windows allows in a name.
    auto stray = folder / "scenes" / L"odd\xD800";
    spill(stray / "scene.json", "{}");
    spill(stray / "scene.json.tmp", "mine");
    auto objects = folder / "scenes" / scene.text() / "objects";
    spill(objects / L"odd\xD800.json.tmp", "mine");

    CHECK(project.scenes(migrations).size() == 1);
    project.sweep();
    CHECK(files::exists(stray / "scene.json.tmp"));
    CHECK(files::exists(objects / L"odd\xD800.json.tmp"));
    CHECK(project.read(scene, schema, migrations).value().size() == 1);

    spill(objects / L"odd\xD800.json", "{ not json");
    refused(project.read(scene, schema, migrations), "invalid", "scenes/" + scene.text() + "/objects/odd\xEF\xBF\xBD.json");
}

// One step for each of the three kinds a project writes outside its objects. Running any of them twice shows.
static void newer(orrery::Migrations& migrations) {
    migrations.add("project", 1, [](orrery::Json&) {});
    migrations.add("scene", 1, [](orrery::Json& file) {
        file["name"] = file["label"];
        file.erase("label");
    });
    migrations.add("settings", 1, [](orrery::Json& file) {
        file["tickRate"] = file["rate"];
        file.erase("rate");
    });
}

TEST_CASE_FIXTURE(Folders, "old scene and settings files are lifted as they're read, and stay old on disk") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "scenes/s_2b8d1x0c9k3m/scene.json", "{\"id\": \"s_2b8d1x0c9k3m\", \"label\": \"Cellar\", \"v\": 1}");
    spill(folder / "settings/simulation.json", "{\"rate\": 30, \"v\": 1}");
    newer(migrations);
    auto before = snapshot(folder);

    auto scenes = project.scenes(migrations);
    REQUIRE(scenes.size() == 1);
    CHECK(scenes[0].name == "Cellar");
    CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(30));
    CHECK(snapshot(folder) == before);
}

TEST_CASE_FIXTURE(Folders, "a new file is written at the latest version, so no step runs on it") {
    newer(migrations);
    auto project = Project::create(folder, "Test", migrations).value();
    auto scene = project.addScene("Attic", migrations).value();

    CHECK(slurp(folder / "project.json") == "{\n  \"name\": \"Test\",\n  \"v\": 2\n}\n");
    CHECK(slurp(folder / "settings/simulation.json") == "{\n  \"seed\": 1,\n  \"tickRate\": 60,\n  \"v\": 2\n}\n");
    CHECK(slurp(folder / "scenes" / scene.text() / "scene.json") ==
          "{\n  \"id\": \"" + scene.text() + "\",\n  \"name\": \"Attic\",\n  \"v\": 2\n}\n");
    REQUIRE(project.scenes(migrations).size() == 1);
    CHECK(project.scenes(migrations)[0].name == "Attic");
}

TEST_CASE_FIXTURE(Folders, "a scene or settings file from a newer Orrery is not used") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "scenes/s_2b8d1x0c9k3m/scene.json", "{\"id\": \"s_2b8d1x0c9k3m\", \"name\": \"Cellar\", \"v\": 9}");
    spill(folder / "settings/simulation.json", "{\"tickRate\": 30, \"v\": 9}");

    REQUIRE(project.scenes(migrations).size() == 1);
    CHECK(project.scenes(migrations)[0].name == "");
    CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(60));
}


// The text of the small file that holds a model's ID.
static std::string small(const char* identity) { return "{\n  \"id\": \"" + std::string(identity) + "\",\n  \"v\": 1\n}\n"; }


static Asset asset(const files::path& file) { return {id("a_2b8d1x0c9k3m"), file}; }


TEST_CASE_FIXTURE(Folders, "adding a model writes its ID beside it") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/box.glb", "model");

    REQUIRE(project.addAsset(asset("models/box.glb")).ok());

    CHECK(slurp(folder / "models/box.glb.json") == small("a_2b8d1x0c9k3m"));
    CHECK(slurp(folder / "models/box.glb") == "model");
}


TEST_CASE_FIXTURE(Folders, "a path that climbs out of the project is refused") {
    auto project = Project::create(folder / "project", "Test", migrations).value();
    spill(folder / "box.glb", "outside");

    for (auto path : {"../box.glb", "C:/box.glb", "/box.glb"}) {
        CAPTURE(path);
        refused(project.addAsset(asset(path)), "invalid", path);
    }
}


TEST_CASE_FIXTURE(Folders, "a path that Windows would read another way is refused and changes nothing") {
    using namespace std::string_literals;

    // A model and its ID inside the project, and another pair beside it, for a bad path to hit.
    auto root = folder / "project";
    auto project = Project::create(root, "Test", migrations).value();
    for (auto model : {root / "models/box.glb", root / "models/sub/box.glb", folder / "box.glb"}) {
        spill(model, "model");
        spill(files::path(model) += ".json", small("a_7f3k2m9q4d1x"));
    }
    auto before = snapshot(folder);

    // Each with how a refusal spells it.
    const std::pair<std::wstring, std::string> paths[] = {
        {L"../box.glb", "../box.glb"},
        {L"C:/box.glb", "C:/box.glb"},
        {L"/box.glb", "/box.glb"},
        {L"//server/share/box.glb", "//server/share/box.glb"},
        {L"models\\box.glb", "models/box.glb"},
        {L"models/box.glb:other", "models/box.glb:other"},
        {L"models/box.glb\0.glb"s, "models/box.glb\0.glb"s},
        {L"models/box\x1f.glb", "models/box\x1f.glb"},
        {L"models/box.glb.", "models/box.glb."},
        {L"models/box.glb ", "models/box.glb "},
        {L"models/sub./box.glb", "models/sub./box.glb"},
        {L"models/sub /box.glb", "models/sub /box.glb"},
        {L"models/./box.glb", "models/./box.glb"},
        {L"models/sub/../box.glb", "models/sub/../box.glb"},
        {L"models//box.glb", "models//box.glb"},
        {L"models/sub//box.glb", "models/sub//box.glb"},
        {L"models/box.glb/", "models/box.glb/"},
        {L"..", ".."},
        {L"box.glb", "box.glb"},
        {L"settings/box.glb", "settings/box.glb"},
    };
    for (const auto& [path, spelled] : paths) {
        CAPTURE(spelled);
        refused(project.addAsset(asset(path)), "invalid", spelled);
        refused(project.eraseAsset(path), "invalid", spelled);
        CHECK(snapshot(folder) == before);
    }
}


TEST_CASE_FIXTURE(Folders, "a file that isn't a model is refused") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "notes.txt", "mine");
    spill(folder / "models/notes.txt", "mine");

    refused(project.addAsset(asset("notes.txt")), "mismatch", "notes.txt");
    refused(project.addAsset(asset("models/notes.txt")), "mismatch", "models/notes.txt");
    CHECK_FALSE(files::exists(folder / "models/notes.txt.json"));
}


TEST_CASE_FIXTURE(Folders, "erasing something that isn't a model is refused and its json stays") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/readme.json", "mine");
    auto before = snapshot(folder);

    refused(project.eraseAsset("project"), "mismatch", "project");
    refused(project.eraseAsset("models/readme"), "mismatch", "models/readme");
    CHECK(snapshot(folder) == before);
}


TEST_CASE_FIXTURE(Folders, "a model added twice is refused the second time") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/box.glb", "model");
    REQUIRE(project.addAsset(asset("models/box.glb")).ok());

    refused(project.addAsset({id("a_7f3k2m9q4d1x"), "models/box.glb"}), "taken", "models/box.glb");
    CHECK(slurp(folder / "models/box.glb.json") == small("a_2b8d1x0c9k3m"));
}


TEST_CASE_FIXTURE(Folders, "a broken small file is never written over") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/box.glb", "model");
    spill(folder / "models/box.glb.json", "{ not json");

    refused(project.addAsset(asset("models/box.glb")), "taken", "models/box.glb");
    CHECK(slurp(folder / "models/box.glb.json") == "{ not json");
}


TEST_CASE_FIXTURE(Folders, "a model is added only by the name it has on disk") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/BOX.GLB", "model");
    files::create_directories(folder / "models/folder.glb");

    for (auto path : {"models/box.glb", "models/gone.glb", "models/folder.glb", "models/BOX.GLB/inner.glb"}) {
        CAPTURE(path);
        refused(project.addAsset(asset(path)), "notFound", path);
    }
    CHECK_FALSE(files::exists(folder / "models/BOX.GLB.json"));
    CHECK(project.addAsset(asset("models/BOX.GLB")).ok());
}


TEST_CASE_FIXTURE(Folders, "erasing a model's ID leaves its source") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/box.glb", "model");
    REQUIRE(project.addAsset(asset("models/box.glb")).ok());
    REQUIRE(files::exists(folder / "models/box.glb.json"));

    CHECK(project.eraseAsset("models/box.glb").ok());
    CHECK_FALSE(files::exists(folder / "models/box.glb.json"));
    CHECK(slurp(folder / "models/box.glb") == "model");
    CHECK(project.eraseAsset("models/box.glb").ok());
}


TEST_CASE_FIXTURE(Folders, "a listed model in a folder can be erased by the file it's listed with") {
    auto project = Project::create(folder, "Test", migrations).value();
    files::path file = u8"models/old lamps/灯 one.gltf";
    spill(folder / file, "model");
    REQUIRE(project.addAsset(asset(file)).ok());

    auto listed = project.assets(migrations);
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].id == id("a_2b8d1x0c9k3m"));
    CHECK(listed[0].file.native() == L"models/old lamps/\u706F one.gltf");

    CHECK(project.eraseAsset(listed[0].file).ok());
    CHECK(project.assets(migrations).empty());
}


TEST_CASE_FIXTURE(Folders, "models list by ID, then by file when two have one ID") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/a.glb.json", small("a_9zzzzzzzzzzz"));
    spill(folder / "models/c.glb.json", small("a_1aaaaaaaaaaa"));
    spill(folder / "models/b/copy.glb.json", small("a_1aaaaaaaaaaa"));

    // None of them has its source, and each ID is still taken.
    auto listed = project.assets(migrations);
    REQUIRE(listed.size() == 3);
    CHECK(listed[0].file == "models/b/copy.glb");
    CHECK(listed[1].file == "models/c.glb");
    CHECK(listed[2].file == "models/a.glb");
}


TEST_CASE_FIXTURE(Folders, "a small file that can't be used is passed over and the others still list") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/broken.glb.json", "{ not json");
    spill(folder / "models/object.glb.json", small("e_7f3k2m9q4d1x"));
    spill(folder / "models/newer.glb.json", "{\"id\": \"a_7f3k2m9q4d1x\", \"v\": 9}");
    spill(folder / "models/readme.json", small("a_1aaaaaaaaaaa"));
    spill(folder / "models/good.glb.json", small("a_2b8d1x0c9k3m"));
    auto before = snapshot(folder);

    auto listed = project.assets(migrations);
    REQUIRE(listed.size() == 1);
    CHECK(listed[0].file == "models/good.glb");
    CHECK(snapshot(folder) == before);
}


TEST_CASE_FIXTURE(Folders, "an old small file is lifted as it's read and stays old on disk") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/box.glb.json", "{\"name\": \"a_2b8d1x0c9k3m\", \"v\": 1}");
    migrations.add("asset", 1, [](orrery::Json& file) {
        file["id"] = file["name"];
        file.erase("name");
    });
    auto before = snapshot(folder);

    CHECK(project.assets(migrations).size() == 1);
    CHECK(snapshot(folder) == before);
}


// A junction, taken away again when this goes, so that cleaning the folder up can't follow it, even
// after a check has failed partway.
struct Junction {
    files::path link;

    Junction(files::path at, files::path target) : link(std::move(at.make_preferred())) {
        auto command = L"mklink /J \"" + link.native() + L"\" \"" + target.make_preferred().native() + L"\" >nul";
        REQUIRE(_wsystem(command.c_str()) == 0);
    }
    ~Junction() {
        std::error_code ignored;
        files::remove(link, ignored);
    }
};


TEST_CASE_FIXTURE(Folders, "a junction that points back at models isn't gone round") {
    auto project = Project::create(folder, "Test", migrations).value();
    spill(folder / "models/box.glb.json", small("a_2b8d1x0c9k3m"));
    Junction round(folder / "models/round", folder / "models");

    CHECK(files::exists(round.link / "box.glb.json"));
    CHECK(project.assets(migrations).size() == 1);
}


TEST_CASE_FIXTURE(Folders, "nothing is added or erased through a junction under models") {
    auto root = folder / "project", outside = folder / "outside";
    auto project = Project::create(root, "Test", migrations).value();
    for (auto place : {outside, outside / "deep"}) {
        spill(place / "box.glb", "model");
        spill(place / "box.glb.json", small("a_7f3k2m9q4d1x"));
        spill(place / "new.glb", "model");
    }
    files::create_directories(root / "models/sub");
    Junction linked(root / "models/sub/linked", outside);
    auto before = snapshot(outside);

    // The second of each has a real folder below the junction.
    for (std::string place : {"models/sub/linked/", "models/sub/linked/deep/"}) {
        CAPTURE(place);
        auto added = project.addAsset(asset(place + "new.glb"));
        refused(added, "invalid", place + "new.glb");
        CHECK(added.error().detail.find("models/sub/linked ") != std::string::npos);

        auto erased = project.eraseAsset(place + "box.glb");
        refused(erased, "invalid", place + "box.glb");
        CHECK(erased.error().detail.find("models/sub/linked ") != std::string::npos);
    }
    CHECK(snapshot(outside) == before);

    refused(project.addAsset(asset("models/gone/new.glb")), "notFound", "models/gone/new.glb");
    CHECK(project.eraseAsset("models/gone/box.glb").ok());
}


TEST_CASE_FIXTURE(Folders, "nothing reaches through models when it is a junction itself") {
    auto root = folder / "project", outside = folder / "outside";
    auto project = Project::create(root, "Test", migrations).value();
    spill(outside / "box.glb", "model");
    spill(outside / "box.glb.json", small("a_7f3k2m9q4d1x"));
    spill(outside / "new.glb", "model");
    spill(outside / "new.glb.json.tmp", "left");
    Junction models(root / "models", outside);
    auto before = snapshot(outside);

    refused(project.addAsset(asset("models/new.glb")), "invalid", "models/new.glb");
    refused(project.eraseAsset("models/box.glb"), "invalid", "models/box.glb");
    project.sweep();
    CHECK(project.assets(migrations).empty());

    auto problems = orrery::validate(project, schema, migrations);
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].file == "models");
    CHECK(problems[0].code == "invalid");

    migrations.add("asset", 1, [](orrery::Json&) {});
    CHECK(orrery::migrate(project, schema, migrations).ok());
    CHECK(snapshot(outside) == before);
}
