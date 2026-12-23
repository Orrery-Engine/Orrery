#include "hub/hub.h"

#include "command/command.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "project/files.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <share.h>
#include <string>
#include <thread>
#include <vector>

using orrery::Hub;
using orrery::Id;
using orrery::Json;
namespace files = std::filesystem;

namespace {

const std::string room = "e_jjm925ftyp4e", door = "e_ddykaf3a78p6", lamp = "e_kk91haf11gg0";

std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void spill(const files::path& file, const std::string& text) {
    files::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

// Every file under a folder with its bytes. The .tmp that a refused swap leaves is not one of the project's files.
std::map<files::path, std::string> snapshot(const files::path& root) {
    std::map<files::path, std::string> found;
    for (const auto& entry : files::recursive_directory_iterator(root))
        if (entry.is_regular_file() && entry.path().extension() != ".tmp") found[entry.path()] = slurp(entry.path());
    return found;
}

// Holds a file so that nothing else can open, replace or delete it.
struct Hold {
    FILE* held;
    explicit Hold(const files::path& file) : held(_wfsopen(file.c_str(), L"rb", _SH_DENYRW)) { REQUIRE(held); }
    ~Hold() { fclose(held); }
};

struct Desk {
    files::path folder = files::temp_directory_path() / ("orrery hub " + std::to_string(orrery::platform::pid()));
    orrery::Schema schema;
    orrery::Migrations migrations;
    const Id scene = Id::parse("s_8xshnvnfwaxp").value();
    std::unique_ptr<Hub> hub;

    Desk() {
        orrery::builtin(schema);
        files::remove_all(folder);
        auto sample = files::path(__FILE__).parent_path().parent_path().parent_path() / "samples" / "minimal";
        files::copy(sample, folder, files::copy_options::recursive);
    }
    ~Desk() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    // Each test calls this once its files are as it wants them.
    void open() { hub = std::move(Hub::open(folder, schema, migrations).value()); }

    orrery::Result<Json> call(const std::string& maker, const std::string& method, const std::string& params = "{}") {
        return hub->run({method, orrery::parse(params).value(), maker});
    }

    files::path file(const std::string& object, Id in = {}) const {
        return folder / "scenes" / (in ? in : scene).text() / "objects" / (object + ".json");
    }

    // The hash of a scene as its files hold it.
    uint64_t reloaded(Id in) const {
        auto project = orrery::Project::open(folder).value();
        orrery::World world(schema);
        for (const auto& record : orrery::ordered(project.read(in, schema, migrations).value())) REQUIRE(orrery::put(world, record).ok());
        return orrery::hash(world);
    }

    Id addScene(const std::string& name) {
        auto made = call("remy", "scene.create", "{\"name\": \"" + name + "\"}").value();
        return Id::parse(made["id"].asText()).value();
    }

    Json value(const std::string& object, const std::string& component, const std::string& field) {
        return call("kit", "object.get", "{\"id\": \"" + object + "\"}").value()[component][field];
    }
};

struct Lighting {
    double level = 1;
};

std::string idOnly(const std::string& id) { return "{\"id\": \"" + id + "\"}"; }

std::string setting(const std::string& id, const std::string& path, const std::string& value) {
    return "{\"id\": \"" + id + "\", \"path\": \"" + path + "\", \"value\": " + value + "}";
}

std::string prefabbed(const std::string& id) {
    return "{\n  \"id\": \"" + id + "\",\n  \"name\": \"Crate\",\n  \"prefab\": \"p_222222222222\",\n  \"v\": 1\n}\n";
}

std::string child(const std::string& id, const std::string& parent) {
    return "{\n  \"id\": \"" + id + "\",\n  \"name\": \"Lid\",\n  \"parent\": \"" + parent + "\",\n  \"v\": 1\n}\n";
}

} // namespace

TEST_CASE_FIXTURE(Desk, "each applied change takes the next number and reaches the disk before the call returns") {
    open();
    auto set = call("remy", "object.set", setting(lamp, "light.lumens", "450")).value();
    CHECK(set["seq"] == Json(1));
    CHECK(slurp(file(lamp)).find("\"lumens\": 450.0") != std::string::npos);
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(call("remy", "object.add", "{\"id\": \"" + door + "\", \"component\": \"light\"}").value()["seq"] == Json(2));
    CHECK(hub->seq() == 2);
}

TEST_CASE_FIXTURE(Desk, "two makers setting different properties of one object both keep their value") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("otis", "object.set", setting(lamp, "transform.position", "[0, 2, 0]"));
    CHECK(call("remy", "notices").value()["notices"] == Json(Json::List{}));
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
    CHECK(orrery::write(value(lamp, "transform", "position")) == orrery::write(orrery::parse("[0.0, 2.0, 0.0]").value()));
}

TEST_CASE_FIXTURE(Desk, "a command for an object another maker just deleted is refused and its file stays gone") {
    open();
    REQUIRE(call("remy", "object.delete", idOnly(lamp)).ok());
    CHECK(call("otis", "object.set", setting(lamp, "light.lumens", "300")).error().code == "notFound");
    CHECK_FALSE(files::exists(file(lamp)));
    CHECK(hub->seq() == 1);
}

TEST_CASE_FIXTURE(Desk, "a reading command changes no file and no number") {
    open();
    auto before = snapshot(folder);
    auto held = hub->hash(scene);
    CHECK(call("remy", "object.get", idOnly(lamp)).ok());
    CHECK(call("remy", "object.list").value()["objects"].asList().size() == 3);
    CHECK(call("remy", "scene.list").ok());
    CHECK(call("remy", "changes", R"({"since": 0})").ok());
    auto status = call("otis", "status").value();
    CHECK(status["seq"] == Json(0));
    CHECK(status["makers"] == Json(Json::List{"otis", "remy"}));
    CHECK(status["problems"].asList().empty());
    CHECK(status["memory"].asInt() > 0);
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Desk, "waiting for changes returns as soon as one is applied") {
    open();
    auto waiting = std::async(std::launch::async, [&] { return call("kit", "changes", R"({"since": 0, "wait": 30000})").value(); });
    // Long enough for the waiter to be waiting, so that a hub that held its lock there would hold this write up.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    auto start = orrery::platform::now();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    auto got = waiting.get();
    CHECK(orrery::platform::now() - start < 5);
    CHECK(got["seq"] == Json(1));
    REQUIRE(got["changes"].asList().size() == 1);
    CHECK(got["changes"][0]["seq"] == Json(1));
    CHECK(got["changes"][0]["maker"] == Json("remy"));
    CHECK(got["changes"][0]["method"] == Json("object.set"));
    CHECK(got["changes"][0]["scene"] == Json(scene.text()));
    CHECK(got["changes"][0]["params"]["value"] == Json(450));
}

TEST_CASE_FIXTURE(Desk, "a wait with nothing to report ends with an empty list") {
    open();
    auto got = call("kit", "changes", R"({"since": 0, "wait": 20})").value();
    CHECK(got["changes"] == Json(Json::List{}));
    CHECK(got["seq"] == Json(0));
}

TEST_CASE_FIXTURE(Desk, "asking for changes from a number the hub hasn't reached is stale at once") {
    open();
    auto start = orrery::platform::now();
    CHECK(call("kit", "changes", R"({"since": 1, "wait": 10000})").error().code == "stale");
    CHECK(orrery::platform::now() - start < 5);
}

TEST_CASE_FIXTURE(Desk, "a project with one broken file opens with the rest and lists the problem") {
    spill(file(door), "{ not json");
    open();
    REQUIRE(hub->problems().size() == 1);
    CHECK(hub->problems()[0].file == "scenes/" + scene.text() + "/objects/" + door + ".json");
    CHECK(call("kit", "object.list").value()["objects"].asList().size() == 2);
}

TEST_CASE_FIXTURE(Desk, "creating with the ID of a broken file is refused and the file keeps its bytes") {
    const std::string broken = "{ not json, and somebody's afternoon";
    spill(file(door), broken);
    open();
    auto made = call("remy", "object.create", "{\"name\": \"Door\", \"scene\": \"Room\", \"id\": \"" + door + "\"}");
    REQUIRE_FALSE(made.ok());
    CHECK(made.error().code == "taken");
    CHECK(made.error().path == "id");
    CHECK(slurp(file(door)) == broken);
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Desk, "creating with an ID that another scene has is refused") {
    open();
    addScene("Yard");
    auto made = call("remy", "object.create", "{\"name\": \"Copy\", \"scene\": \"Yard\", \"id\": \"" + lamp + "\"}");
    CHECK(made.error().code == "taken");
}

TEST_CASE_FIXTURE(Desk, "a prefab's instance and its child are both listed as problems") {
    spill(file("e_222222222222"), prefabbed("e_222222222222"));
    spill(file("e_333333333333"), child("e_333333333333", "e_222222222222"));
    open();
    std::vector<std::string> named;
    for (const auto& problem : hub->problems()) named.push_back(files::path(problem.file).stem().string());
    std::ranges::sort(named);
    CHECK(named == std::vector<std::string>{"e_222222222222", "e_333333333333"});
}

TEST_CASE_FIXTURE(Desk, "an ID used in two scenes loads from the earlier one only") {
    const auto later = Id::parse("s_zzzzzzzzzzzz").value();
    spill(folder / "scenes" / later.text() / "scene.json",
          "{\n  \"id\": \"" + later.text() + "\",\n  \"name\": \"Yard\",\n  \"v\": 1\n}\n");
    spill(file(lamp, later), "{\n  \"id\": \"" + lamp + "\",\n  \"name\": \"Other\",\n  \"v\": 1\n}\n");
    open();
    // One for each of the two files, and no more.
    CHECK(hub->problems().size() == 2);
    auto listed = call("kit", "object.list", R"({"scene": "Yard"})").value()["objects"];
    CHECK(listed.asList().empty());
    CHECK(call("kit", "object.get", idOnly(lamp)).value()["name"] == Json("Lamp"));
    // Writing the lamp's file doesn't settle it, with the same ID still in the other scene.
    REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", "450")).ok());
    CHECK(hub->problems().size() == 2);
}

TEST_CASE_FIXTURE(Desk, "a new object gets its ID written into the logged params") {
    open();
    auto made = call("remy", "object.create", R"({"name": "Chair", "scene": "Room"})").value();
    auto id = made["id"].asText();
    CHECK(files::exists(file(id)));
    auto logged = call("kit", "changes", R"({"since": 0})").value()["changes"][0];
    CHECK(logged["params"]["id"] == Json(id));
    CHECK_FALSE(logged["params"].has("scene"));
    CHECK(logged["scene"] == Json(scene.text()));
}

TEST_CASE_FIXTURE(Desk, "a new scene is listed with its objects and logged with its ID") {
    open();
    auto yard = call("remy", "scene.create", R"({"name": "Yard"})").value();
    CHECK(yard["seq"] == Json(1));
    auto id = yard["id"].asText();
    REQUIRE(call("remy", "object.create", "{\"name\": \"Tree\", \"scene\": \"" + id + "\"}").ok());

    auto scenes = call("kit", "scene.list").value()["scenes"].asList();
    REQUIRE(scenes.size() == 2);
    for (const auto& each : scenes) {
        CHECK(each["name"] == Json(each["id"] == Json(id) ? "Yard" : "Room"));
        CHECK(each["objects"] == Json(each["id"] == Json(id) ? 1 : 3));
    }
    auto logged = call("kit", "changes", R"({"since": 0})").value()["changes"][0];
    CHECK(logged["method"] == Json("scene.create"));
    CHECK(logged["params"]["id"] == Json(id));
    CHECK(logged["scene"] == Json(id));
    CHECK(call("kit", "object.list").value()["objects"].asList().size() == 4);
    CHECK(call("kit", "object.list", R"({"scene": "Yard"})").value()["objects"].asList().size() == 1);
}

TEST_CASE_FIXTURE(Desk, "a new object goes where its parent is, and a scene that says otherwise is refused") {
    open();
    auto yard = addScene("Yard");
    auto under = "{\"name\": \"Shelf\", \"parent\": \"" + room + "\"";
    auto shelf = call("remy", "object.create", under + "}").value();
    CHECK(files::exists(file(shelf["id"].asText())));
    CHECK(call("remy", "object.create", under + ", \"scene\": \"Room\"}").ok());

    auto refused = call("remy", "object.create", under + ", \"scene\": \"Yard\"}");
    CHECK(refused.error().code == "invalid");
    CHECK(refused.error().path == "scene");
    CHECK(call("remy", "object.list", "{\"under\": \"" + room + "\", \"scene\": \"Yard\"}").error().path == "scene");
    CHECK(call("remy", "object.create", R"({"name": "Loose"})").error().path == "scene");
    CHECK(call("remy", "object.create", R"({"name": "Loose", "scene": "Attic"})").error().code == "notFound");
    CHECK(call("remy", "object.create", R"({"name": "Loose", "parent": "e_222222222222"})").error().path == "parent");
    CHECK(call("remy", "object.set", "{\"id\": \"" + lamp + "\", \"scene\": \"Room\"}").error().code == "unknown");
    CHECK(hub->hash(yard) == reloaded(yard));
}

TEST_CASE_FIXTURE(Desk, "a name two scenes share is refused and says to use the ID") {
    open();
    addScene("Room");
    auto made = call("remy", "object.create", R"({"name": "Chair", "scene": "Room"})");
    REQUIRE_FALSE(made.ok());
    CHECK(made.error().path == "scene");
    CHECK(made.error().detail.find("ID") != std::string::npos);
    CHECK(call("remy", "object.create", "{\"name\": \"Chair\", \"scene\": \"" + scene.text() + "\"}").ok());
}

TEST_CASE_FIXTURE(Desk, "the hub's own methods refuse unknown params and an empty maker") {
    open();
    for (std::string method : {"scene.list", "scene.create", "changes", "status", "notices"}) {
        CAPTURE(method);
        auto extra = call("remy", method, R"({"nmae": "x"})");
        CHECK(extra.error().code == "unknown");
        CHECK(extra.error().path == "nmae");
        CHECK(call("", method).error().path == "maker");
    }
    CHECK(call("remy", "scene.create").error().path == "name");
    CHECK(call("remy", "changes").error().path == "since");
    CHECK(call("remy", "changes", R"({"since": 0, "wait": 30001})").error().path == "wait");
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Desk, "several makers writing at once use every number once and the disk matches") {
    open();
    constexpr int makers = 6, writes = 20;
    std::vector<std::future<std::vector<int64_t>>> running;
    for (int maker = 0; maker < makers; maker++)
        running.push_back(std::async(std::launch::async, [&, maker] {
            std::vector<int64_t> taken;
            for (int each = 0; each < writes; each++) {
                auto name = "maker" + std::to_string(maker);
                auto done = each % 2 ? call(name, "object.set", setting(lamp, "light.lumens", std::to_string(maker * 100 + each)))
                                     : call(name, "object.create", "{\"name\": \"Box\", \"parent\": \"" + room + "\"}");
                taken.push_back(done.ok() ? done.value()["seq"].asInt() : -1);
            }
            return taken;
        }));
    std::vector<int64_t> every;
    for (auto& each : running) {
        auto taken = each.get();
        every.insert(every.end(), taken.begin(), taken.end());
    }
    std::ranges::sort(every);
    REQUIRE(every.size() == makers * writes);
    for (size_t index = 0; index < every.size(); index++) CHECK(every[index] == static_cast<int64_t>(index + 1));
    CHECK(reloaded(scene) == hub->hash(scene));
}

TEST_CASE_FIXTURE(Desk, "a save refused because the file is held changes nothing and takes no number") {
    open();
    auto before = snapshot(folder);
    auto held = hub->hash(scene);
    {
        Hold hold(file(lamp));
        CHECK(call("remy", "object.set", setting(lamp, "light.lumens", "450")).error().code == "busy");
    }
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 0);
    CHECK(hub->problems().empty());
    CHECK(call("kit", "changes", R"({"since": 0})").value()["changes"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "a delete with one file held open leaves the world, the files and the number as they were") {
    open();
    auto before = snapshot(folder);
    auto held = hub->hash(scene);
    {
        // The lamp's file is the last of the three to be erased.
        Hold hold(file(lamp));
        CHECK(call("remy", "object.delete", idOnly(room)).error().code == "busy");
    }
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 0);
    CHECK(hub->problems().empty());
}

TEST_CASE_FIXTURE(Desk, "a file that can't be put back after a refusal is listed as a problem") {
    open();
    // A folder where the door's temporary file goes, so that the door can be erased and not written again.
    auto blocked = file(door);
    blocked += ".tmp";
    files::create_directory(blocked);
    {
        Hold hold(file(lamp));
        CHECK_FALSE(call("remy", "object.delete", idOnly(room)).ok());
    }
    REQUIRE(hub->problems().size() == 1);
    CHECK(hub->problems()[0].file == "scenes/" + scene.text() + "/objects/" + door + ".json");
    CHECK(hub->seq() == 0);

    files::remove(blocked);
    REQUIRE(call("remy", "object.set", setting(door, "name", "\"Hatch\"")).ok());
    CHECK(hub->problems().empty());
}

TEST_CASE_FIXTURE(Desk, "an object too big for its file is refused and nothing changes") {
    open();
    auto before = snapshot(folder);
    auto held = hub->hash(scene);
    // Small enough to be a value, and over the limit once the rest of the file is around it.
    Json params = Json::Map{{"id", lamp}, {"path", "name"}, {"value", std::string(orrery::textLimit - 16, 'x')}};
    auto set = hub->run({"object.set", params, "remy"});
    REQUIRE_FALSE(set.ok());
    CHECK(set.error().code == "invalid");
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Desk, "replaying the log into a fresh copy of the scene gives the same objects") {
    auto copy = folder;
    copy += " copy";
    files::remove_all(copy);
    files::copy(folder, copy, files::copy_options::recursive);
    open();

    addScene("Yard");
    REQUIRE(call("remy", "object.create", R"({"name": "Tree", "scene": "Yard"})").ok());
    auto chair = call("remy", "object.create", R"({"name": "Chair", "scene": "Room", "components": {"light": {"lumens": 5}}})")
                     .value()["id"]
                     .asText();
    REQUIRE(call("otis", "object.create", "{\"name\": \"Cushion\", \"parent\": \"" + chair + "\"}").ok());
    REQUIRE(call("otis", "object.set", setting(lamp, "light.lumens", "450")).ok());
    REQUIRE(call("otis", "object.remove", "{\"id\": \"" + lamp + "\", \"component\": \"transform\"}").ok());
    REQUIRE(call("remy", "object.add", "{\"id\": \"" + door + "\", \"component\": \"light\"}").ok());
    REQUIRE(call("remy", "object.delete", idOnly(chair)).ok());

    auto project = orrery::Project::open(copy).value();
    orrery::World world(schema);
    for (const auto& record : orrery::ordered(project.read(scene, schema, migrations).value())) REQUIRE(orrery::put(world, record).ok());
    orrery::Commands commands(schema, migrations);
    orrery::Random ids(1);
    const auto log = call("kit", "changes", R"({"since": 0})").value();
    for (const auto& change : log["changes"].asList()) {
        if (change["scene"] != Json(scene.text())) continue;
        CHECK(commands.apply(world, {change["method"].asText(), change["params"], change["maker"].asText()}, ids).ok());
    }
    CHECK(orrery::hash(world) == hub->hash(scene));
    files::remove_all(copy);
}

TEST_CASE_FIXTURE(Desk, "opening a hub removes the temporary files that killed writes left") {
    auto left = file(lamp);
    left += ".tmp";
    spill(left, "half");
    open();
    CHECK_FALSE(files::exists(left));
}

TEST_CASE_FIXTURE(Desk, "a file the hub writes or erases is no longer listed as a problem") {
    // Good objects on one line each, which the hub lays out its own way when it next writes them.
    spill(file(lamp), "{\"id\": \"" + lamp + "\", \"name\": \"Lamp\", \"v\": 1}");
    spill(file(door), "{\"id\": \"" + door + "\", \"name\": \"Door\", \"v\": 1}");
    open();
    REQUIRE(hub->problems().size() == 2);
    REQUIRE(call("remy", "object.set", setting(lamp, "name", "\"Lantern\"")).ok());
    CHECK(hub->problems().size() == 1);
    REQUIRE(call("remy", "object.delete", idOnly(door)).ok());
    CHECK(hub->problems().empty());
}

TEST_CASE_FIXTURE(Desk, "a later value stands and the earlier maker is told both values") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
    CHECK(second["replaced"]["value"] == Json(450.0));
    CHECK_FALSE(second.has("notices"));
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["object"] == Json(lamp));
    CHECK(told[0]["path"] == Json("light.lumens"));
    CHECK(told[0]["yours"] == Json(450.0));
    CHECK(told[0]["theirs"] == Json(300.0));
    CHECK(told[0]["by"] == Json("otis"));
    CHECK(told[0]["seq"] == second["seq"]);
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
    CHECK(call("remy", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "a maker who had seen the earlier value replaces it without a notice") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("otis", "object.get", idOnly(lamp));
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK_FALSE(second.has("replaced"));
    CHECK(call("remy", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "asking for status doesn't count as seeing a value") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("otis", "status").ok());
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
    CHECK(second["replaced"]["value"] == Json(450.0));
    CHECK(call("remy", "notices").value()["notices"].asList().size() == 1);
}

TEST_CASE_FIXTURE(Desk, "a list, a call for notices or a new scene doesn't count as seeing") {
    open();
    const std::vector<std::pair<std::string, std::string>> requests = {
        {"scene.list", "{}"}, {"object.list", "{}"}, {"notices", "{}"}, {"scene.create", R"({"name": "Yard"})"}};
    for (const auto& [method, params] : requests) {
        CAPTURE(method);
        call("remy", "object.set", setting(lamp, "light.lumens", "450"));
        REQUIRE(call("otis", method, params).ok());
        CHECK(call("otis", "object.set", setting(lamp, "light.lumens", "300")).value().has("replaced"));
    }
}

TEST_CASE_FIXTURE(Desk, "a refused command doesn't count as seeing a value") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    CHECK_FALSE(call("otis", "object.get", idOnly("e_222222222222")).ok());
    CHECK_FALSE(call("otis", "object.set", setting(lamp, "light.lumens", "\"dim\"")).ok());
    CHECK_FALSE(call("otis", "changes", R"({"since": 9})").ok());
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
}

TEST_CASE_FIXTURE(Desk, "getting one object doesn't count as seeing another") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("otis", "object.get", idOnly(door)).ok());
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
}

TEST_CASE_FIXTURE(Desk, "a maker who has read the changes replaces a value without a notice") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("otis", "changes", R"({"since": 0})").ok());
    CHECK_FALSE(call("otis", "object.set", setting(lamp, "light.lumens", "300")).value().has("replaced"));
    CHECK(call("remy", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "changes asked from past what a maker was shown leave the rest unseen") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    auto at = call("otis", "status").value()["seq"];
    Json since = Json::Map{{"since", at}};
    CHECK(hub->run({"changes", since, "otis"}).value()["changes"] == Json(Json::List{}));
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
}

TEST_CASE_FIXTURE(Desk, "a client reading on from its last seq isn't told about what it read") {
    open();
    auto readOn = [&](Json since) {
        return hub->run({"changes", Json::Map{{"since", since}}, "otis"}).value()["seq"];
    };
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    auto first = readOn(0);
    call("remy", "object.set", setting(lamp, "name", "\"Lantern\""));
    auto next = readOn(first);
    call("remy", "object.set", setting(door, "name", "\"Hatch\""));
    readOn(next);
    CHECK_FALSE(call("otis", "object.set", setting(lamp, "light.lumens", "300")).value().has("replaced"));
    CHECK_FALSE(call("otis", "object.set", setting(lamp, "name", "\"Torch\"")).value().has("replaced"));
    CHECK_FALSE(call("otis", "object.set", setting(door, "name", "\"Gate\"")).value().has("replaced"));
}

TEST_CASE_FIXTURE(Desk, "an object got before a gap in the changes stays seen") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("remy", "object.set", setting(door, "name", "\"Hatch\""));
    REQUIRE(call("otis", "object.get", idOnly(lamp)).ok());
    REQUIRE(call("otis", "changes", R"({"since": 2})").ok());
    CHECK_FALSE(call("otis", "object.set", setting(lamp, "light.lumens", "300")).value().has("replaced"));
    CHECK(call("otis", "object.set", setting(door, "name", "\"Gate\"")).value().has("replaced"));
}

TEST_CASE_FIXTURE(Desk, "a maker who renamed an object is still told about its lumens") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    CHECK_FALSE(call("otis", "object.set", setting(lamp, "name", "\"Lantern\"")).value().has("replaced"));
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
    CHECK(second["replaced"]["value"] == Json(450.0));
    // The lumens are his own write now.
    CHECK_FALSE(call("otis", "object.set", setting(lamp, "light.lumens", "200")).value().has("replaced"));
}

TEST_CASE_FIXTURE(Desk, "an object created again with the same ID holds its new maker's writes") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("otis", "object.get", idOnly(lamp)).ok());
    REQUIRE(call("kit", "object.delete", idOnly(lamp)).ok());
    Json again = Json::Map{{"id", lamp},
                           {"name", "Lamp"},
                           {"scene", "Room"},
                           {"components", Json::Map{{"light", Json::Map{{"lumens", 500}}}}}};
    REQUIRE(hub->run({"object.create", again, "kit"}).ok());
    auto second = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("kit"));
    CHECK(second["replaced"]["value"] == Json(500.0));
}

TEST_CASE_FIXTURE(Desk, "a value given when an object was created is its maker's write") {
    open();
    auto made = call("remy", "object.create", R"({"name": "Torch", "scene": "Room", "components": {"light": {"lumens": 450}}})");
    auto torch = made.value()["id"].asText();
    auto second = call("otis", "object.set", setting(torch, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
    CHECK(second["replaced"]["value"] == Json(450.0));
}

TEST_CASE_FIXTURE(Desk, "an added component is its maker's write, and another with a longer name isn't") {
    schema.add<Lighting>("lighting", "", {orrery::field("level", &Lighting::level)});
    spill(file(door), "{\n  \"id\": \"" + door + "\",\n  \"lighting\": {},\n  \"name\": \"Door\",\n  \"v\": 1\n}\n");
    open();
    call("remy", "object.add", "{\"id\": \"" + door + "\", \"component\": \"light\"}");
    CHECK_FALSE(call("otis", "object.set", setting(door, "lighting.level", "2")).value().has("replaced"));
    auto second = call("kit", "object.set", setting(door, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
    CHECK(second["replaced"]["value"] == Json(800.0));
}

TEST_CASE_FIXTURE(Desk, "adding a component keeps who wrote a component with a longer name") {
    schema.add<Lighting>("lighting", "", {orrery::field("level", &Lighting::level)});
    spill(file(door), "{\n  \"id\": \"" + door + "\",\n  \"lighting\": {},\n  \"name\": \"Door\",\n  \"v\": 1\n}\n");
    open();
    call("remy", "object.set", setting(door, "lighting.level", "2"));
    REQUIRE(call("otis", "object.add", "{\"id\": \"" + door + "\", \"component\": \"light\"}").ok());
    CHECK(call("kit", "object.set", setting(door, "lighting.level", "3")).value()["replaced"]["by"] == Json("remy"));
}

TEST_CASE_FIXTURE(Desk, "a notice about a name or a parent carries the old and new ones") {
    open();
    call("remy", "object.set", setting(lamp, "name", "\"Lantern\""));
    call("remy", "object.set", setting(lamp, "parent", "\"" + door + "\""));
    call("otis", "object.set", setting(lamp, "name", "\"Torch\""));
    call("kit", "object.set", setting(lamp, "parent", "null"));
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 2);
    CHECK(told[0]["yours"] == Json("Lantern"));
    CHECK(told[0]["theirs"] == Json("Torch"));
    CHECK(told[1]["yours"] == Json(door));
    CHECK(told[1]["theirs"] == Json());
    CHECK(told[1]["by"] == Json("kit"));
}

TEST_CASE_FIXTURE(Desk, "a notice waits through a refused request and rides on the next one") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    CHECK_FALSE(call("remy", "object.get", idOnly("e_222222222222")).ok());
    auto next = call("remy", "object.list").value();
    CHECK(next["notices"].asList().size() == 1);
    CHECK_FALSE(call("remy", "object.list").value().has("notices"));
}

TEST_CASE_FIXTURE(Desk, "a maker waiting for changes gets the notice with the answer") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    auto waiting = std::async(std::launch::async, [&] { return call("remy", "changes", R"({"since": 1, "wait": 30000})").value(); });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    // Otis hasn't been heard from, so he hasn't seen Remy's value whenever the waiter gets there.
    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    auto got = waiting.get();
    CHECK(got["changes"].asList().size() == 1);
    REQUIRE(got["notices"].asList().size() == 1);
    CHECK(got["notices"][0]["theirs"] == Json(300.0));
}

TEST_CASE_FIXTURE(Desk, "every value replaced among eight makers gives one notice to the one who lost it") {
    open();
    constexpr int makers = 8, writes = 25;
    struct Seen {
        std::vector<std::pair<std::string, Json>> replaced; // by the maker, as notices should word it, under who lost
        std::vector<Json> told;
    };
    std::vector<std::future<Seen>> running;
    for (int maker = 0; maker < makers; maker++)
        running.push_back(std::async(std::launch::async, [&, maker] {
            Seen seen;
            auto name = "maker" + std::to_string(maker);
            auto keep = [&](const Json& result) {
                for (const auto& notice : result["notices"].asList()) seen.told.push_back(notice);
            };
            for (int each = 0; each < writes; each++) {
                const double wanted = maker * 100 + each;
                auto done = call(name, "object.set", setting(lamp, "light.lumens", std::to_string(wanted))).value();
                keep(done);
                if (done.has("replaced"))
                    seen.replaced.emplace_back(done["replaced"]["by"].asText(), Json::Map{{"by", name},
                                                                                          {"object", lamp},
                                                                                          {"path", "light.lumens"},
                                                                                          {"seq", done["seq"]},
                                                                                          {"theirs", wanted},
                                                                                          {"yours", done["replaced"]["value"]}});
            }
            return seen;
        }));

    std::vector<std::pair<std::string, std::string>> replaced, told; // who lost, and the notice as text
    for (int maker = 0; maker < makers; maker++) {
        auto seen = running[maker].get();
        auto name = "maker" + std::to_string(maker);
        for (const auto& [loser, notice] : seen.replaced) replaced.emplace_back(loser, orrery::write(notice));
        for (const auto& notice : seen.told) told.emplace_back(name, orrery::write(notice));
    }
    // What was still waiting after each maker's last write.
    for (int maker = 0; maker < makers; maker++) {
        auto name = "maker" + std::to_string(maker);
        const auto last = call(name, "notices").value();
        for (const auto& notice : last["notices"].asList()) told.emplace_back(name, orrery::write(notice));
    }
    // Each maker's first write replaces somebody's, unless it was the very first of all.
    CHECK(replaced.size() >= makers - 1);
    std::ranges::sort(replaced);
    std::ranges::sort(told);
    CHECK(replaced == told);
}
