// What a project does when a link in it points out of its folder. Every "outside" here is a folder
// the test made beside the project.
#include "core/platform.h"
#include "describe/builtin.h"
#include "project/validate.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

using orrery::Asset;
using orrery::Id;
using orrery::Prefab;
using orrery::Project;
using orrery::Record;
namespace files = std::filesystem;

static std::string bytes(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}


static void put(const files::path& file, const std::string& text) {
    files::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}


// Every file under a folder with its bytes.
static std::map<files::path, std::string> everything(const files::path& root) {
    std::map<files::path, std::string> found;
    for (const auto& entry : files::recursive_directory_iterator(root)) {
        found[entry.path()] = entry.is_regular_file() ? bytes(entry.path()) : "";
    }

    return found;
}


static bool mklink(const std::wstring& kind, files::path at, files::path target) {
    auto command =
        L"mklink " + kind + L" \"" + at.make_preferred().native() + L"\" \"" + target.make_preferred().native() + L"\" >nul 2>&1";
    return _wsystem(command.c_str()) == 0;
}


// A link, taken away again when this goes, so that cleaning the folder up can't follow it, even
// after a check has failed partway. The kind is mklink's: /J junction, /H hard link, none for a
// file link.
struct Linked {
    files::path link;

    Linked(const std::wstring& kind, const files::path& at, const files::path& target) : link(at) { REQUIRE(mklink(kind, at, target)); }
    ~Linked() {
        std::error_code ignored;
        files::remove(link, ignored);
    }
};


template <class T> static void turnedAway(const orrery::Result<T>& outcome, const std::string& path) {
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "invalid");
    CHECK(outcome.error().path == path);
}


struct Reach {
    files::path folder = files::temp_directory_path() / ("orrery reach " + std::to_string(orrery::platform::pid()));
    files::path root = folder / "project";
    files::path outside = folder / "outside";
    orrery::Schema schema;
    orrery::Migrations migrations;

    Id scene = Id::parse("s_8xshnvnfwaxp").value();
    Id door = Id::parse("e_ddykaf3a78p6").value();
    Id lamp = Id::parse("p_7f3k2m9q4d1x").value();

    // How a refusal spells each place.
    std::string sceneFolder = "scenes/s_8xshnvnfwaxp";
    std::string sceneFile = sceneFolder + "/scene.json";
    std::string objects = sceneFolder + "/objects";
    std::string doorFile = objects + "/e_ddykaf3a78p6.json";
    std::string lampFile = "prefabs/p_7f3k2m9q4d1x.json";

    Reach() {
        orrery::builtin(schema);
        files::remove_all(folder);
        files::create_directories(outside);
    }
    ~Reach() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    // A copy of samples/minimal with a prefab and a model in it too.
    Project sample() {
        auto source = files::path(__FILE__).parent_path().parent_path().parent_path();
        files::copy(source / "samples/minimal", root, files::copy_options::recursive);

        auto project = Project::open(root).value();
        REQUIRE(project.savePrefab(prefab()).ok());
        put(root / "models/box.glb", "model");
        REQUIRE(project.addAsset({Id::parse("a_2b8d1x0c9k3m").value(), "models/box.glb"}).ok());
        return project;
    }

    Prefab prefab() {
        Record top;
        top.id = door;
        top.name = "Lamp";

        Prefab made{lamp, "Lamp", top.id, {}};
        made.objects[top.id] = top;
        return made;
    }

    Record renamed() {
        Record made;
        made.id = door;
        made.name = "Gate";
        return made;
    }

    // Moves a folder of the project outside, for a junction to stand where it was. A half-written
    // file goes with it, for sweep to find.
    files::path moved(const std::string& place, const std::string& half) {
        auto there = outside / "held";
        files::rename(root / place, there);
        put(there / half, "half");
        return there;
    }

    // A file outside with what the project's file held, for a link to stand in its place.
    files::path copied(const std::string& place) {
        auto there = outside / files::path(place).filename();
        files::copy_file(root / place, there);
        files::remove(root / place);
        return there;
    }

    // False where Windows won't make a file link. CI's machine has the right, so there it fails.
    bool fileLinks() {
        put(folder / "probe", "probe");
        if (mklink(L"", folder / "probed", folder / "probe")) {
            files::remove(folder / "probed");
            return true;
        }

        size_t length = 0;
        getenv_s(&length, nullptr, 0, "CI");
        REQUIRE(length == 0);
        MESSAGE("Windows refused a file link here, so this case didn't run.");
        return false;
    }

    void listedOnce(const Project& project, const std::string& link) {
        auto problems = orrery::validate(project, schema, migrations);
        REQUIRE(problems.size() == 1);
        CHECK(problems[0].file == link);
        CHECK(problems[0].code == "invalid");
    }

    // sweep gives nothing back, so all it's asked is to leave outside alone. migrate refuses too.
    void untouched(Project& project, const std::string& kind) {
        auto before = everything(outside);
        project.sweep();
        CHECK_MESSAGE(everything(outside) == before, "sweep changed what's outside");

        migrations.add(kind, 1, [](orrery::Json&) {});
        auto outcome = orrery::migrate(project, schema, migrations);
        REQUIRE_FALSE(outcome.ok());
        CHECK(outcome.error().code == "invalid");
        CHECK_MESSAGE(everything(outside) == before, "migrate changed what's outside");
    }
};


TEST_CASE_FIXTURE(Reach, "a project opened through a junction to its own root works as usual") {
    sample();
    Linked shortcut(L"/J", folder / "shortcut", root);

    auto project = Project::open(folder / "shortcut").value();
    CHECK(project.scenes(migrations).size() == 1);
    CHECK(project.read(scene, schema, migrations).value().size() == 3);
    CHECK(project.save(scene, renamed()).ok());
    CHECK(orrery::validate(project, schema, migrations).empty());
}


TEST_CASE_FIXTURE(Reach, "nothing reaches through scenes when it's a junction") {
    auto project = sample();
    auto there = moved("scenes", "s_8xshnvnfwaxp/scene.json.tmp");
    Linked scenes(L"/J", root / "scenes", there);
    auto before = everything(outside);

    CHECK(project.scenes(migrations).empty());
    turnedAway(project.read(scene, schema, migrations), "scenes");
    turnedAway(project.save(scene, renamed()), "scenes");
    turnedAway(project.erase(scene, door), "scenes");
    turnedAway(project.addScene("Attic", migrations), "scenes");
    CHECK(everything(outside) == before);

    listedOnce(project, "scenes");
    untouched(project, "scene");
}


TEST_CASE_FIXTURE(Reach, "nothing reaches through a scene's folder when it's a junction") {
    auto project = sample();
    auto there = moved(sceneFolder, "scene.json.tmp");
    Linked linked(L"/J", root / sceneFolder, there);
    auto before = everything(outside);

    CHECK(project.scenes(migrations).empty());
    turnedAway(project.read(scene, schema, migrations), sceneFolder);
    turnedAway(project.save(scene, renamed()), sceneFolder);
    turnedAway(project.erase(scene, door), sceneFolder);
    CHECK(everything(outside) == before);

    listedOnce(project, sceneFolder);
    untouched(project, "object");
}


TEST_CASE_FIXTURE(Reach, "nothing reaches through a scene's objects folder when it's a junction") {
    auto project = sample();
    auto there = moved(objects, "e_ddykaf3a78p6.json.tmp");
    Linked linked(L"/J", root / objects, there);
    auto before = everything(outside);

    turnedAway(project.read(scene, schema, migrations), objects);
    turnedAway(project.save(scene, renamed()), objects);
    turnedAway(project.erase(scene, door), objects);
    CHECK(everything(outside) == before);

    listedOnce(project, objects);
    untouched(project, "object");
}


TEST_CASE_FIXTURE(Reach, "nothing reaches through prefabs when it's a junction") {
    auto project = sample();
    auto there = moved("prefabs", "p_7f3k2m9q4d1x.json.tmp");
    Linked linked(L"/J", root / "prefabs", there);
    auto before = everything(outside);

    CHECK(project.prefabs().empty());
    turnedAway(project.prefab(lamp, schema, migrations), "prefabs");
    turnedAway(project.savePrefab(prefab()), "prefabs");
    turnedAway(project.erasePrefab(lamp), "prefabs");
    CHECK(everything(outside) == before);

    listedOnce(project, "prefabs");
    untouched(project, "prefab");
}


TEST_CASE_FIXTURE(Reach, "nothing reaches through settings when it's a junction") {
    auto project = sample();
    auto there = moved("settings", "simulation.json.tmp");
    put(there / "simulation.json", "{\"tickRate\": 30, \"v\": 1}");
    Linked linked(L"/J", root / "settings", there);

    CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(60));
    listedOnce(project, "settings");
    untouched(project, "settings");
}


TEST_CASE_FIXTURE(Reach, "a new project writes nothing through a junction at settings") {
    files::create_directories(root);
    Linked linked(L"/J", root / "settings", outside);

    turnedAway(Project::create(root, "Test", migrations), "settings");
    CHECK(files::is_empty(outside));
}


TEST_CASE_FIXTURE(Reach, "a save doesn't write through a hard link at its temporary file") {
    auto project = sample();
    put(outside / "victim", "mine");
    Linked half(L"/H", root / (doorFile + ".tmp"), outside / "victim");

    turnedAway(project.save(scene, renamed()), doorFile);
    CHECK(bytes(outside / "victim") == "mine");
}


TEST_CASE_FIXTURE(Reach, "a new project doesn't write through a hard link at a temporary file") {
    put(outside / "victim", "mine");
    files::create_directories(root);
    Linked half(L"/H", root / ".gitattributes.tmp", outside / "victim");

    turnedAway(Project::create(root, "Test", migrations), ".gitattributes");
    CHECK(bytes(outside / "victim") == "mine");
}


TEST_CASE_FIXTURE(Reach, "a save doesn't write through a file link at its temporary file") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    put(outside / "victim", "mine");
    Linked half(L"", root / (doorFile + ".tmp"), outside / "victim");

    turnedAway(project.save(scene, renamed()), doorFile);
    CHECK(bytes(outside / "victim") == "mine");
    CHECK_FALSE(files::is_symlink(root / doorFile));
}


TEST_CASE_FIXTURE(Reach, "a hard link where a file goes is read, and nothing outside changes") {
    auto project = sample();
    put(root / "settings/simulation.json", "{\n  \"tickRate\": 30,\n  \"v\": 1\n}\n");

    std::vector<std::unique_ptr<Linked>> links;
    for (std::string place : {doorFile, sceneFile, lampFile, std::string("settings/simulation.json"), std::string("project.json"),
                              std::string("models/box.glb.json")}) {
        auto there = copied(place);
        links.push_back(std::make_unique<Linked>(L"/H", root / place, there));
    }
    auto before = everything(outside);

    CHECK(Project::open(root).ok());
    CHECK(project.read(scene, schema, migrations).value().size() == 3);
    CHECK(project.scenes(migrations).size() == 1);
    CHECK(project.prefab(lamp, schema, migrations).ok());
    CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(30));
    CHECK(project.assets(migrations).size() == 1);
    CHECK(orrery::validate(project, schema, migrations).empty());

    CHECK(project.save(scene, renamed()).ok());
    CHECK(project.savePrefab(prefab()).ok());
    CHECK(project.erase(scene, door).ok());
    CHECK(project.erasePrefab(lamp).ok());
    CHECK(project.eraseAsset("models/box.glb").ok());
    CHECK(everything(outside) == before);
}


TEST_CASE_FIXTURE(Reach, "an object's file that is a file link is refused") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    auto there = copied(doorFile);
    Linked linked(L"", root / doorFile, there);
    auto before = everything(outside);

    listedOnce(project, doorFile);
    turnedAway(project.read(scene, schema, migrations), doorFile);
    turnedAway(project.save(scene, renamed()), doorFile);
    turnedAway(project.erase(scene, door), doorFile);
    CHECK(everything(outside) == before);
    untouched(project, "object");
}


TEST_CASE_FIXTURE(Reach, "a scene, prefab or settings file that is a file link isn't read") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    put(root / "settings/simulation.json", "{\"tickRate\": 30, \"v\": 1}");
    auto held = copied("settings/simulation.json");
    Linked settings(L"", root / "settings/simulation.json", held);
    auto kept = copied(lampFile);
    Linked prefabbed(L"", root / lampFile, kept);
    auto named = copied(sceneFile);
    Linked scened(L"", root / sceneFile, named);

    CHECK(project.settings("simulation", migrations)["tickRate"] == orrery::Json(60));
    turnedAway(project.prefab(lamp, schema, migrations), lampFile);
    CHECK(project.scenes(migrations).empty());
    turnedAway(project.read(scene, schema, migrations), sceneFile);

    auto problems = orrery::validate(project, schema, migrations);
    for (const auto& file : {std::string("settings/simulation.json"), lampFile, sceneFile}) {
        CAPTURE(file);
        CHECK(std::ranges::count(problems, file, &orrery::Problem::file) == 1);
    }
    CHECK(problems.size() == 3);
}


TEST_CASE_FIXTURE(Reach, "a project.json that is a file link doesn't open") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    auto there = copied("project.json");
    Linked linked(L"", root / "project.json", there);

    turnedAway(Project::open(root), "project.json");
    listedOnce(project, "project.json");
}


TEST_CASE_FIXTURE(Reach, "a model's small file that is a file link isn't read or erased") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    auto there = copied("models/box.glb.json");
    Linked linked(L"", root / "models/box.glb.json", there);

    CHECK(project.assets(migrations).empty());
    listedOnce(project, "models/box.glb.json");
    turnedAway(project.eraseAsset("models/box.glb"), "models/box.glb.json");
    untouched(project, "asset");
}


TEST_CASE_FIXTURE(Reach, "a model whose source is a file link gets no ID") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    put(outside / "far.glb", "model");
    Linked linked(L"", root / "models/far.glb", outside / "far.glb");

    turnedAway(project.addAsset({Id::parse("a_7f3k2m9q4d1x").value(), "models/far.glb"}), "models/far.glb");
    CHECK_FALSE(files::exists(root / "models/far.glb.json"));
    listedOnce(project, "models/far.glb");
}


TEST_CASE_FIXTURE(Reach, "a junction where an object's file goes is refused and listed") {
    auto project = sample();
    files::remove(root / doorFile);
    put(outside / "kept", "mine");
    Linked linked(L"/J", root / doorFile, outside);
    auto before = everything(outside);

    turnedAway(project.read(scene, schema, migrations), doorFile);
    turnedAway(project.save(scene, renamed()), doorFile);
    turnedAway(project.erase(scene, door), doorFile);
    listedOnce(project, doorFile);
    untouched(project, "object");
    CHECK(everything(outside) == before);
}


TEST_CASE_FIXTURE(Reach, "a file link to nothing at an object's file is refused and listed") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    files::remove(root / doorFile);
    Linked linked(L"", root / doorFile, outside / "nothing");

    turnedAway(project.read(scene, schema, migrations), doorFile);
    turnedAway(project.save(scene, renamed()), doorFile);
    turnedAway(project.erase(scene, door), doorFile);
    listedOnce(project, doorFile);
    CHECK(files::is_empty(outside));
}


TEST_CASE_FIXTURE(Reach, "a file link to nothing at a temporary file is refused and listed") {
    if (!fileLinks()) {
        return;
    }

    auto project = sample();
    Linked half(L"", root / (doorFile + ".tmp"), outside / "nothing");

    turnedAway(project.save(scene, renamed()), doorFile);
    listedOnce(project, doorFile + ".tmp");
    CHECK(files::is_empty(outside));
}


TEST_CASE_FIXTURE(Reach, "a file link to nothing at project.json stops a new project being made") {
    if (!fileLinks()) {
        return;
    }

    files::create_directories(root);
    Linked linked(L"", root / "project.json", outside / "nothing");

    turnedAway(Project::create(root, "Test", migrations), "project.json");
    CHECK(std::distance(files::directory_iterator(root), files::directory_iterator()) == 1);
    CHECK(files::is_empty(outside));
}


TEST_CASE_FIXTURE(Reach, "a migration is refused at every linked folder and writes nothing") {
    // project.json is behind, a real file that no link here touches.
    migrations.add("project", 1, [](orrery::Json&) {});

    for (std::string place : {std::string("scenes"), sceneFolder, objects, std::string("prefabs"), std::string("settings"),
                              std::string("models"), std::string("models/deeper")}) {
        CAPTURE(place);
        files::remove_all(root);
        files::remove_all(outside);
        files::create_directories(outside);

        auto project = sample();
        files::create_directories(root / place);
        files::rename(root / place, outside / "held");
        Linked link(L"/J", root / place, outside / "held");
        auto inside = everything(root);
        auto before = everything(outside);

        turnedAway(orrery::migrate(project, schema, migrations), place);
        CHECK(everything(root) == inside);
        CHECK(everything(outside) == before);
    }
}


// The three from job 47, about models.

// The text of the small file that holds a model's ID.
static std::string smallFile(const char* identity) { return "{\n  \"id\": \"" + std::string(identity) + "\",\n  \"v\": 1\n}\n"; }


static Asset model(const files::path& file) { return {Id::parse("a_2b8d1x0c9k3m").value(), file}; }


TEST_CASE_FIXTURE(Reach, "a junction that points back at models isn't gone round") {
    auto project = Project::create(folder, "Test", migrations).value();
    put(folder / "models/box.glb", "model");
    put(folder / "models/box.glb.json", smallFile("a_2b8d1x0c9k3m"));
    Linked round(L"/J", folder / "models/round", folder / "models");

    CHECK(files::exists(round.link / "box.glb.json"));
    CHECK(project.assets(migrations).size() == 1);
    listedOnce(project, "models/round");
}


TEST_CASE_FIXTURE(Reach, "nothing is added or erased through a junction under models") {
    auto project = Project::create(root, "Test", migrations).value();
    for (auto place : {outside, outside / "deep"}) {
        put(place / "box.glb", "model");
        put(place / "box.glb.json", smallFile("a_7f3k2m9q4d1x"));
        put(place / "new.glb", "model");
    }
    files::create_directories(root / "models/sub");
    Linked linked(L"/J", root / "models/sub/linked", outside);
    auto before = everything(outside);

    // The second of each has a real folder below the junction.
    for (std::string place : {"models/sub/linked/", "models/sub/linked/deep/"}) {
        CAPTURE(place);
        auto added = project.addAsset(model(place + "new.glb"));
        turnedAway(added, place + "new.glb");
        CHECK(added.error().detail.find("models/sub/linked ") != std::string::npos);

        auto erased = project.eraseAsset(place + "box.glb");
        turnedAway(erased, place + "box.glb");
        CHECK(erased.error().detail.find("models/sub/linked ") != std::string::npos);
    }
    CHECK(everything(outside) == before);

    auto gone = project.addAsset(model("models/gone/new.glb"));
    REQUIRE_FALSE(gone.ok());
    CHECK(gone.error().code == "notFound");
    CHECK(project.eraseAsset("models/gone/box.glb").ok());
}


TEST_CASE_FIXTURE(Reach, "nothing reaches through models when it is a junction itself") {
    auto project = Project::create(root, "Test", migrations).value();
    put(outside / "box.glb", "model");
    put(outside / "box.glb.json", smallFile("a_7f3k2m9q4d1x"));
    put(outside / "new.glb", "model");
    put(outside / "new.glb.json.tmp", "left");
    Linked models(L"/J", root / "models", outside);
    auto before = everything(outside);

    turnedAway(project.addAsset(model("models/new.glb")), "models/new.glb");
    turnedAway(project.eraseAsset("models/box.glb"), "models/box.glb");
    project.sweep();
    CHECK(project.assets(migrations).empty());

    auto problems = orrery::validate(project, schema, migrations);
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].file == "models");
    CHECK(problems[0].code == "invalid");

    migrations.add("asset", 1, [](orrery::Json&) {});
    turnedAway(orrery::migrate(project, schema, migrations), "models");
    CHECK(everything(outside) == before);
}
