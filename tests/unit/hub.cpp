#include "desk.h"

#include "core/hash.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

struct Lighting {
    double level = 1;
};

std::string prefabbed(const std::string& id) {
    return "{\n  \"id\": \"" + id + "\",\n  \"name\": \"Crate\",\n  \"prefab\": \"p_222222222222\",\n  \"v\": 1\n}\n";
}

std::string child(const std::string& id, const std::string& parent) {
    return "{\n  \"id\": \"" + id + "\",\n  \"name\": \"Lid\",\n  \"parent\": \"" + parent + "\",\n  \"v\": 1\n}\n";
}

// The params that put an object under another, or at the top when no parent is given.
std::string moving(const std::string& object, const std::string& parent = "") {
    return setting(object, "parent", parent.empty() ? "null" : "\"" + parent + "\"");
}

// The params of an object.move, to the top when no parent is given.
std::string moved(const std::string& object, const std::string& parent = "") {
    return "{\"id\": \"" + object + "\", \"parent\": " + (parent.empty() ? "null" : "\"" + parent + "\"") + "}";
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

TEST_CASE_FIXTURE(Desk, "opening a hub leaves a temporary file that another process may be about to swap in") {
    auto temporary = file(lamp);
    temporary += ".tmp";
    spill(temporary, "half");
    open();
    CHECK(slurp(temporary) == "half");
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

TEST_CASE_FIXTURE(Desk, "an instance of a prefab that is there loads with its child") {
    spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
    spill(file("e_222222222222"), prefabbed("e_222222222222"));
    spill(file("e_333333333333"), child("e_333333333333", "e_222222222222"));
    open();
    CHECK(hub->problems().empty());
    // The sample's three, the instance, the prefab's lid and the child.
    CHECK(call("kit", "object.list").value()["objects"].asList().size() == 6);
}

TEST_CASE_FIXTURE(Desk, "an instance whose derived ID an earlier scene has isn't loaded") {
    const auto later = Id::parse("s_zzzzzzzzzzzz").value();
    const auto lid = orrery::derive(Id::parse("e_222222222222").value(), Id::parse("e_555555555555").value()).text();
    spill(folder / "scenes" / later.text() / "scene.json",
          "{\n  \"id\": \"" + later.text() + "\",\n  \"name\": \"Yard\",\n  \"v\": 1\n}\n");
    spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
    spill(file(lid), "{\n  \"id\": \"" + lid + "\",\n  \"name\": \"First\",\n  \"v\": 1\n}\n");
    spill(file("e_222222222222", later), prefabbed("e_222222222222"));
    open();
    CHECK(call("kit", "object.list", R"({"scene": "Yard"})").value()["objects"].asList().empty());
    CHECK(call("kit", "object.get", idOnly(lid)).value()["name"] == Json("First"));
    CHECK(hub->problems().size() == 2);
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
        Pin hold(file(lamp));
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
        Pin hold(file(lamp));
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
        Pin hold(file(lamp));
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
    remember();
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
    REQUIRE(call("remy", "undo").ok());
    REQUIRE(call("remy", "redo").ok());
    REQUIRE(call("remy", "undo").ok());
    CHECK(replayed() == hub->hash(scene));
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
    auto readOn = [&](Json since) { return hub->run({"changes", Json::Map{{"since", since}}, "otis"}).value()["seq"]; };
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
    Json again =
        Json::Map{{"id", lamp}, {"name", "Lamp"}, {"scene", "Room"}, {"components", Json::Map{{"light", Json::Map{{"lumens", 500}}}}}};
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

TEST_CASE_FIXTURE(Desk, "a delete tells the maker whose value went, with the old value") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    auto deleted = call("otis", "object.delete", idOnly(lamp)).value();
    CHECK_FALSE(deleted.has("replaced"));
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0] ==
          Json(Json::Map{{"object", lamp}, {"path", "light.lumens"}, {"yours", 450.0}, {"gone", true}, {"by", "otis"}, {"seq", 2}}));
}

TEST_CASE_FIXTURE(Desk, "a remove tells the maker of a value in the component") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("otis", "object.remove", "{\"id\": \"" + lamp + "\", \"component\": \"light\"}").ok());
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["path"] == Json("light.lumens"));
    CHECK(told[0]["yours"] == Json(450.0));
    CHECK(told[0]["gone"] == Json(true));
    CHECK_FALSE(told[0].has("theirs"));
}

TEST_CASE_FIXTURE(Desk, "a remove tells whoever created the component about it once") {
    open();
    auto made = call("remy", "object.create", R"({"name": "Torch", "scene": "Room", "components": {"light": {"lumens": 450}}})");
    auto torch = made.value()["id"].asText();
    call("remy", "object.set", setting(torch, "light.lumens", "500"));
    REQUIRE(call("otis", "object.remove", "{\"id\": \"" + torch + "\", \"component\": \"light\"}").ok());
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["path"] == Json("light"));
    CHECK(told[0]["yours"] == Json(Json::Map{{"lumens", 500.0}}));
    CHECK(told[0]["gone"] == Json(true));
}

TEST_CASE_FIXTURE(Desk, "removing light says nothing about a component called lighting") {
    schema.add<Lighting>("lighting", "", {orrery::field("level", &Lighting::level)});
    spill(file(door), "{\n  \"id\": \"" + door + "\",\n  \"light\": {},\n  \"lighting\": {},\n  \"name\": \"Door\",\n  \"v\": 1\n}\n");
    open();
    call("remy", "object.set", setting(door, "lighting.level", "2"));
    REQUIRE(call("otis", "object.remove", "{\"id\": \"" + door + "\", \"component\": \"light\"}").ok());
    CHECK(call("remy", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "a maker who had seen a value takes it away without a notice") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("otis", "object.get", idOnly(lamp)).ok());
    SUBCASE("by removing") { REQUIRE(call("otis", "object.remove", "{\"id\": \"" + lamp + "\", \"component\": \"light\"}").ok()); }
    SUBCASE("by deleting") { REQUIRE(call("otis", "object.delete", idOnly(lamp)).ok()); }
    CHECK(call("remy", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "a creator who set a value later gets one notice for the whole object") {
    open();
    auto made = call("remy", "object.create", R"({"name": "Torch", "scene": "Room", "components": {"light": {}}})");
    auto torch = made.value()["id"].asText();
    call("remy", "object.set", setting(torch, "light.lumens", "450"));
    const auto whole = call("remy", "object.get", idOnly(torch)).value();
    REQUIRE(call("otis", "object.delete", idOnly(torch)).ok());
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["path"] == Json(""));
    CHECK(told[0]["yours"] == whole);
    CHECK(told[0]["gone"] == Json(true));
}

TEST_CASE_FIXTURE(Desk, "a delete by a maker who saw the create tells of the later set alone") {
    open();
    auto made = call("remy", "object.create", R"({"name": "Torch", "scene": "Room", "components": {"light": {}}})");
    auto torch = made.value()["id"].asText();
    REQUIRE(call("otis", "object.get", idOnly(torch)).ok());
    call("remy", "object.set", setting(torch, "light.lumens", "450"));
    REQUIRE(call("otis", "object.delete", idOnly(torch)).ok());
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["path"] == Json("light.lumens"));
}

TEST_CASE_FIXTURE(Desk, "two makers with writes in one deleted object each hear about their own") {
    open();
    auto made = call("remy", "object.create", R"({"name": "Torch", "scene": "Room", "components": {"light": {}}})");
    auto torch = made.value()["id"].asText();
    call("kit", "object.set", setting(torch, "light.lumens", "450"));
    // Kit's set took Remy's lumens, and that notice is read here so that only the delete's are left.
    REQUIRE(call("remy", "notices").value()["notices"].asList().size() == 1);
    REQUIRE(call("otis", "object.delete", idOnly(torch)).ok());
    auto remy = call("remy", "notices").value()["notices"].asList();
    REQUIRE(remy.size() == 1);
    CHECK(remy[0]["path"] == Json(""));
    auto kit = call("kit", "notices").value()["notices"].asList();
    REQUIRE(kit.size() == 1);
    CHECK(kit[0]["path"] == Json("light.lumens"));
    CHECK(kit[0]["yours"] == Json(450.0));
}

TEST_CASE_FIXTURE(Desk, "a delete tells the writers of objects further down") {
    open();
    auto under = [&](const std::string& parent) {
        return call("kit", "object.create", "{\"name\": \"Box\", \"parent\": \"" + parent + "\"}").value()["id"].asText();
    };
    auto deepest = under(under(lamp));
    call("remy", "object.set", setting(deepest, "name", "\"Coin\""));
    REQUIRE(call("kit", "object.delete", idOnly(lamp)).ok());
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["object"] == Json(deepest));
    CHECK(told[0]["path"] == Json("name"));
    CHECK(told[0]["yours"] == Json("Coin"));
}

TEST_CASE_FIXTURE(Desk, "deleting an object says nothing about a component removed from it earlier") {
    open();
    REQUIRE(call("otis", "object.remove", "{\"id\": \"" + lamp + "\", \"component\": \"light\"}").ok());
    REQUIRE(call("kit", "object.delete", idOnly(lamp)).ok());
    CHECK(call("otis", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "a refused delete tells nobody") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    {
        Pin held(file(lamp));
        REQUIRE_FALSE(call("otis", "object.delete", idOnly(lamp)).ok());
    }
    CHECK(call("remy", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "each value taken among eight makers is told once to the one who wrote it") {
    open();
    constexpr int makers = 8, turns = 60;
    const auto light = "{\"id\": \"" + lamp + "\", \"component\": \"light\"}";

    std::vector<std::future<std::vector<Json>>> running;
    for (int maker = 0; maker < makers; maker++)
        running.push_back(std::async(std::launch::async, [&, maker] {
            std::mt19937 random(maker);
            auto name = "maker" + std::to_string(maker);
            std::vector<Json> told;
            for (int turn = 0; turn < turns; turn++) {
                const auto lumens = std::to_string(1000 + maker * 100 + turn); // no two writes alike
                orrery::Result<Json> done = Json();
                switch (random() % 7) {
                case 0:
                    done = call(name, "object.remove", light);
                    break;
                case 1:
                    done = call(name, "object.add", light);
                    break;
                case 2:
                    done = call(name, "object.delete", idOnly(lamp));
                    break;
                case 3:
                    done = call(name, "object.create",
                                "{\"name\": \"Lamp\", \"scene\": \"Room\", \"id\": \"" + lamp +
                                    "\", \"components\": {\"light\": {\"lumens\": " + lumens + "}}}");
                    break;
                default:
                    done = call(name, "object.set", setting(lamp, "light.lumens", lumens));
                }
                if (done.ok())
                    for (const auto& notice : done.value()["notices"].asList()) told.push_back(notice);
            }
            return told;
        }));

    std::map<std::string, std::vector<Json>> told; // by who was told
    for (int maker = 0; maker < makers; maker++) told["maker" + std::to_string(maker)] = running[maker].get();
    for (auto& [name, notices] : told) {
        const auto last = call(name, "notices").value();
        for (const auto& notice : last["notices"].asList()) notices.push_back(notice);
    }

    // Nobody has read anything, so a value another maker took is owed one notice, on its own or inside a wider one.
    int owed = 0;
    std::string writer; // of the lumens now there, if a maker wrote them
    double lumens = 0;
    const auto log = call("kit", "changes", R"({"since": 0})").value();
    for (const auto& change : log["changes"].asList()) {
        const auto maker = change["maker"].asText(), method = change["method"].asText();
        // An add is refused while the lamp has its light, so one in the log takes nothing.
        if (!writer.empty() && method != "object.add") {
            const Json value(lumens);
            int heard = 0;
            for (const auto& notice : told[writer]) {
                const Json& yours = notice["yours"];
                heard += yours == value || (yours.isMap() && (yours["lumens"] == value || yours["light"]["lumens"] == value));
            }
            CAPTURE(writer);
            CAPTURE(lumens);
            CAPTURE(method);
            CHECK(heard == (maker == writer ? 0 : 1));
            owed += maker != writer;
        }
        writer.clear();
        if (method == "object.set") {
            writer = maker;
            lumens = change["params"]["value"].asNumber();
        }
        if (method == "object.create") {
            writer = maker;
            lumens = change["params"]["components"]["light"]["lumens"].asNumber();
        }
    }
    CHECK(owed > 0);
}

TEST_CASE_FIXTURE(Desk, "undo puts back a maker's own change and refuses when someone else wrote since") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    CHECK(call("remy", "undo").value()["seq"] == Json(2));
    CHECK(value(lamp, "light", "lumens") == Json()); // the default again, which a file leaves out
    CHECK(reloaded(scene) == hub->hash(scene));

    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    auto refused = call("remy", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().path == "light.lumens");
    CHECK(refused.error().got == lamp);
    CHECK(refused.error().detail.find("otis") == 0);
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
    CHECK(hub->seq() == 4);
}

TEST_CASE_FIXTURE(Desk, "a maker can undo once another has undone what they wrote over it") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    CHECK_FALSE(call("remy", "undo").ok());
    REQUIRE(call("otis", "undo").ok());
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
    REQUIRE(call("remy", "undo").ok());
    CHECK(value(lamp, "light", "lumens") == Json()); // the default again, which a file leaves out
}

TEST_CASE_FIXTURE(Desk, "a maker's own later write doesn't hide another's from their undo") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    call("remy", "object.set", setting(lamp, "light.lumens", "500"));
    REQUIRE(call("remy", "undo").ok());
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
}

TEST_CASE_FIXTURE(Desk, "a value set on a component stops another maker undoing its add") {
    schema.add<Lighting>("lighting", "", {orrery::field("level", &Lighting::level)});
    open();
    call("remy", "object.add", "{\"id\": \"" + door + "\", \"component\": \"light\"}");
    call("otis", "object.add", "{\"id\": \"" + door + "\", \"component\": \"lighting\"}");
    call("otis", "object.set", setting(door, "lighting.level", "2"));
    // lighting only starts with the same letters as light.
    REQUIRE(call("remy", "undo").ok());
    REQUIRE(call("remy", "redo").ok());
    call("otis", "object.set", setting(door, "light.lumens", "300"));
    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(value(door, "light", "lumens") == Json(300.0));
}

TEST_CASE_FIXTURE(Desk, "a component added afresh by another maker stops the undo of its value") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("otis", "object.remove", "{\"id\": \"" + lamp + "\", \"component\": \"light\"}").ok());
    REQUIRE(call("otis", "object.add", "{\"id\": \"" + lamp + "\", \"component\": \"light\"}").ok());
    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(value(lamp, "light", "lumens") == Json());
}

TEST_CASE_FIXTURE(Desk, "a create can't be undone once another maker has put something under it") {
    open();
    auto shelf = call("remy", "object.create", R"({"name": "Shelf", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("otis", "object.create", "{\"name\": \"Book\", \"parent\": \"" + shelf + "\"}").ok());
    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(files::exists(file(shelf)));
    CHECK(call("kit", "object.list").value()["objects"].asList().size() == 5);
}

TEST_CASE_FIXTURE(Desk, "a delete can't be redone once another maker has added under it") {
    open();
    REQUIRE(call("remy", "object.delete", idOnly(room)).ok());
    REQUIRE(call("remy", "undo").ok());
    REQUIRE(call("otis", "object.create", "{\"name\": \"Book\", \"parent\": \"" + room + "\"}").ok());
    CHECK(call("remy", "redo").error().code == "conflict");
    CHECK(call("kit", "object.list").value()["objects"].asList().size() == 4);
}

TEST_CASE_FIXTURE(Desk, "a create stays while another maker's delete needs it as a parent") {
    open();
    auto shelf = call("otis", "object.create", R"({"name": "Shelf", "scene": "Room"})").value()["id"].asText();
    auto book = call("remy", "object.create", "{\"name\": \"Book\", \"parent\": \"" + shelf + "\"}").value()["id"].asText();
    REQUIRE(call("remy", "object.delete", idOnly(book)).ok());
    auto refused = call("otis", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().got == shelf);
    CHECK(refused.error().detail.find("remy") == 0);
    REQUIRE(call("remy", "undo").ok());
    REQUIRE(call("remy", "undo").ok());
    CHECK(call("otis", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a create stays while another maker's move needs it as a parent") {
    open();
    auto shelf = call("otis", "object.create", R"({"name": "Shelf", "scene": "Room"})").value()["id"].asText();
    call("remy", "object.set", setting(lamp, "parent", "\"" + shelf + "\""));
    call("remy", "object.set", setting(lamp, "parent", "null"));
    CHECK(call("otis", "undo").error().code == "conflict");
    CHECK(files::exists(file(shelf)));
}

TEST_CASE_FIXTURE(Desk, "a move can't be undone into a loop that another maker has made") {
    open();
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "null")).ok());
    REQUIRE(call("kit", "object.set", setting(room, "parent", "\"" + lamp + "\"")).ok());
    auto refused = call("remy", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().got == room);
    CHECK(refused.error().detail.find("kit") == 0);
    REQUIRE(call("kit", "undo").ok());
    REQUIRE(call("remy", "undo").ok());
    CHECK(call("kit", "object.get", idOnly(lamp)).value()["parent"] == Json(room));
}

TEST_CASE_FIXTURE(Desk, "an undo is refused when it would leave another maker's undo making a loop") {
    open();
    REQUIRE(call("remy", "object.set", moving(lamp)).ok());
    REQUIRE(call("remy", "object.set", moving(room, lamp)).ok());
    REQUIRE(call("kit", "object.set", moving(room)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp, room)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp)).ok());

    auto refused = call("kit", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().path == "parent");
    CHECK(refused.error().got == lamp);
    CHECK(refused.error().detail.find("otis") == 0);

    REQUIRE(call("otis", "undo").ok());
    REQUIRE(call("otis", "undo").ok());
    REQUIRE(call("kit", "undo").ok());
    CHECK(call("kit", "object.get", idOnly(room)).value()["parent"] == Json(lamp));
}

TEST_CASE_FIXTURE(Desk, "a loop through an object further up also refuses the undo") {
    open();
    auto hall = call("remy", "object.create", R"({"name": "Hall", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("remy", "object.set", moving(lamp, hall)).ok());
    REQUIRE(call("remy", "object.set", moving(room, lamp)).ok());
    REQUIRE(call("kit", "object.set", moving(room)).ok());
    REQUIRE(call("otis", "object.set", moving(hall, room)).ok());
    REQUIRE(call("otis", "object.set", moving(hall)).ok());

    auto refused = call("kit", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().got == hall);
    CHECK(refused.error().detail.find("otis") == 0);

    REQUIRE(call("otis", "undo").ok());
    REQUIRE(call("otis", "undo").ok());
    CHECK(call("kit", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a loop two makers made between them names whoever's link closes it") {
    open();
    auto hall = call("remy", "object.create", R"({"name": "Hall", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("remy", "object.set", moving(lamp)).ok());
    REQUIRE(call("remy", "object.set", moving(room, lamp)).ok());
    REQUIRE(call("remy", "object.set", moving(hall, room)).ok());
    REQUIRE(call("kit", "object.set", moving(room)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp, hall)).ok());
    REQUIRE(call("remy", "object.set", moving(hall)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp)).ok());

    // Only two steps back is the lamp under the hall while the hall is under the room.
    auto refused = call("kit", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().got == hall);
    CHECK(refused.error().detail.find("remy") == 0);

    REQUIRE(call("remy", "undo").ok());
    CHECK(call("kit", "undo").error().detail.find("otis") == 0);
    REQUIRE(call("otis", "undo").ok());
    REQUIRE(call("otis", "undo").ok());
    CHECK(call("kit", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a loop through an object another maker has since deleted refuses the undo") {
    open();
    auto hall = call("remy", "object.create", R"({"name": "Hall", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("remy", "object.set", moving(lamp)).ok());
    REQUIRE(call("remy", "object.set", moving(room, lamp)).ok());
    REQUIRE(call("kit", "object.set", moving(room)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp, hall)).ok());
    REQUIRE(call("otis", "object.set", moving(hall, room)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp)).ok());
    REQUIRE(call("otis", "object.delete", idOnly(hall)).ok());

    auto refused = call("kit", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().detail.find("otis") == 0);

    for (int step = 0; step < 4; step++) {
        REQUIRE(call("otis", "undo").ok());
    }
    CHECK(call("kit", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a later move that closes no loop leaves the undo free") {
    open();
    auto hall = call("remy", "object.create", R"({"name": "Hall", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("remy", "object.set", moving(lamp)).ok());
    REQUIRE(call("remy", "object.set", moving(room, lamp)).ok());
    REQUIRE(call("kit", "object.set", moving(room)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp, hall)).ok());
    CHECK(call("kit", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a redo is refused when it would leave another maker's undo making a loop") {
    open();
    REQUIRE(call("remy", "object.set", moving(lamp)).ok());
    REQUIRE(call("kit", "object.set", moving(room, lamp)).ok());
    REQUIRE(call("kit", "undo").ok());
    REQUIRE(call("otis", "object.set", moving(lamp, room)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp)).ok());

    auto refused = call("kit", "redo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().detail.find("otis") == 0);

    REQUIRE(call("otis", "undo").ok());
    REQUIRE(call("otis", "undo").ok());
    CHECK(call("kit", "redo").ok());
}

TEST_CASE_FIXTURE(Desk, "a loop between other objects, seen only by stepping back, lets the undo in") {
    open();
    auto hall = call("remy", "object.create", R"({"name": "Hall", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("remy", "object.set", moving(lamp, hall)).ok());
    REQUIRE(call("remy", "object.set", moving(door, lamp)).ok());
    REQUIRE(call("kit", "object.set", moving(door)).ok());
    REQUIRE(call("otis", "object.set", moving(lamp)).ok());
    // By hand, so no undo entry steps the hall back out from under the lamp.
    spill(file(hall), child(hall, lamp));
    hub->rescan();
    CHECK(call("kit", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a move can be undone after another maker deleted something under what moved") {
    open();
    auto hall = call("remy", "object.create", R"({"name": "Hall", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("remy", "object.set", setting(room, "parent", "\"" + hall + "\"")).ok());
    REQUIRE(call("otis", "object.delete", idOnly(lamp)).ok());
    REQUIRE(call("remy", "undo").ok());
    CHECK_FALSE(call("kit", "object.get", idOnly(room)).value().has("parent"));
}

TEST_CASE_FIXTURE(Desk, "a new change ends what its maker could redo, and a new scene doesn't") {
    open();
    CHECK(call("remy", "undo").error().code == "notFound");
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    CHECK(call("remy", "redo").error().code == "notFound");
    REQUIRE(call("remy", "undo").ok());
    addScene("Yard");
    REQUIRE(call("remy", "redo").ok());
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
    REQUIRE(call("remy", "undo").ok());
    call("remy", "object.set", setting(door, "name", "\"Hatch\""));
    CHECK(call("remy", "redo").error().code == "notFound");
    // The scene that was made has no undo of its own.
    REQUIRE(call("remy", "undo").ok());
    CHECK(call("remy", "undo").error().code == "notFound");
    CHECK(call("kit", "scene.list").value()["scenes"].asList().size() == 2);
}

TEST_CASE_FIXTURE(Desk, "undoing a delete brings back every object and value in its own scene") {
    open();
    auto yard = addScene("Yard");
    auto tree = call("remy", "object.create", R"({"name": "Tree", "scene": "Yard", "components": {"light": {"lumens": 5}}})")
                    .value()["id"]
                    .asText();
    auto leaf = call("remy", "object.create", "{\"name\": \"Leaf\", \"parent\": \"" + tree + "\"}").value()["id"].asText();
    const auto wasRoom = hub->hash(scene), wasYard = hub->hash(yard);
    REQUIRE(call("remy", "object.delete", idOnly(tree)).ok());
    REQUIRE(call("remy", "object.delete", idOnly(room)).ok());

    REQUIRE(call("remy", "undo").ok());
    REQUIRE(call("remy", "undo").ok());
    CHECK(hub->hash(scene) == wasRoom);
    CHECK(hub->hash(yard) == wasYard);
    CHECK(files::exists(file(leaf, yard)));
    CHECK(files::exists(file(lamp)));
    CHECK(reloaded(scene) == wasRoom);
    CHECK(reloaded(yard) == wasYard);
}

TEST_CASE_FIXTURE(Desk, "undoing a remove brings the component's values back") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    const auto was = hub->hash(scene);
    REQUIRE(call("kit", "object.remove", "{\"id\": \"" + lamp + "\", \"component\": \"light\"}").ok());
    REQUIRE(call("kit", "undo").ok());
    CHECK(hub->hash(scene) == was);
    CHECK(reloaded(scene) == was);
    CHECK(call("otis", "object.set", setting(lamp, "light.lumens", "300")).value()["replaced"]["by"] == Json("remy"));
}

TEST_CASE_FIXTURE(Desk, "a file put where a deleted one was keeps its bytes and the undo is taken") {
    open();
    const std::string theirs = "somebody's own file";
    REQUIRE(call("remy", "object.delete", idOnly(room)).ok());
    spill(file(lamp), theirs);
    const auto held = hub->hash(scene);
    CHECK(call("remy", "undo").error().code == "taken");
    CHECK(slurp(file(lamp)) == theirs);
    CHECK(hub->hash(scene) == held);
    CHECK_FALSE(files::exists(file(door)));
    CHECK(hub->seq() == 1);
    files::remove(file(lamp));
    CHECK(call("remy", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a file held open partway through an undo leaves everything as it was") {
    open();
    REQUIRE(call("remy", "object.delete", idOnly(room)).ok());
    auto before = snapshot(folder);
    const auto held = hub->hash(scene);
    // The lamp's is the last of the three to be written, by way of this file.
    auto temporary = file(lamp);
    temporary += ".tmp";
    spill(temporary, "");
    {
        Pin hold(temporary);
        CHECK(call("remy", "undo").error().code == "busy");
    }
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 1);
    CHECK(hub->problems().empty());
    CHECK(call("remy", "undo").ok());
    CHECK(reloaded(scene) == hub->hash(scene));

    // And with the object's own file held, while redo erases the three.
    before = snapshot(folder);
    {
        Pin hold(file(lamp));
        CHECK(call("remy", "redo").error().code == "busy");
    }
    CHECK(snapshot(folder) == before);
    CHECK(call("remy", "redo").ok());
}

TEST_CASE_FIXTURE(Desk, "undo, redo and undo again land on the same hash each time") {
    open();
    const auto before = hub->hash(scene);
    REQUIRE(call("remy", "object.delete", idOnly(room)).ok());
    const auto after = hub->hash(scene);
    for (int round = 0; round < 3; round++) {
        REQUIRE(call("remy", "undo").ok());
        CHECK(hub->hash(scene) == before);
        REQUIRE(call("remy", "redo").ok());
        CHECK(hub->hash(scene) == after);
    }
    REQUIRE(call("remy", "undo").ok());
    CHECK(reloaded(scene) == before);
}

TEST_CASE_FIXTURE(Desk, "after an undo the earlier writer is told when their value is replaced") {
    open();
    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    call("kit", "object.delete", idOnly(lamp));
    REQUIRE(call("kit", "undo").ok());
    auto second = call("remy", "object.set", setting(lamp, "light.lumens", "450")).value();
    CHECK(second["replaced"]["by"] == Json("otis"));
    // Nobody had written the name, so it's down to whoever undid.
    CHECK(call("remy", "object.set", setting(lamp, "name", "\"Torch\"")).value()["replaced"]["by"] == Json("kit"));
    // Once for the delete, and once for the value the undo brought back being replaced.
    auto told = call("otis", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 2);
    CHECK(told[0]["gone"] == Json(true));
    CHECK(told[1]["theirs"] == Json(450.0));
}

TEST_CASE_FIXTURE(Desk, "a value seen before an undo put it back hasn't been seen since") {
    open();
    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    call("kit", "object.set", setting(lamp, "light.lumens", "400"));
    REQUIRE(call("remy", "object.get", idOnly(lamp)).ok());
    REQUIRE(call("kit", "undo").ok());
    CHECK(call("remy", "object.set", setting(lamp, "light.lumens", "450")).value()["replaced"]["by"] == Json("otis"));
}

TEST_CASE_FIXTURE(Desk, "an undone set on an inner object takes out its override or puts the old one back") {
    const std::string box = "e_222222222222";
    auto lid = crate(box);
    const auto plain = slurp(file(box));
    REQUIRE(call("remy", "object.set", setting(lid, "light.lumens", "300")).ok());
    const auto dimmed = slurp(file(box));
    REQUIRE(call("remy", "object.set", setting(lid, "light.lumens", "200")).ok());
    REQUIRE(call("remy", "undo").ok());
    CHECK(slurp(file(box)) == dimmed);
    REQUIRE(call("remy", "undo").ok());
    CHECK(slurp(file(box)) == plain);
    CHECK(reloaded(scene) == hub->hash(scene));
}

TEST_CASE_FIXTURE(Desk, "an undone delete of an instance brings back its overrides with the same bytes") {
    const std::string box = "e_222222222222";
    auto lid = crate(box);
    REQUIRE(call("remy", "object.set", setting(lid, "light.lumens", "300")).ok());
    REQUIRE(call("remy", "object.create", "{\"name\": \"Moth\", \"parent\": \"" + box + "\"}").ok());
    const auto before = snapshot(folder);
    const auto held = hub->hash(scene);
    auto deleted = call("remy", "object.delete", idOnly(box)).value();
    CHECK(deleted["deleted"].asList().size() == 3);
    CHECK_FALSE(files::exists(file(box)));
    REQUIRE(call("remy", "undo").ok());
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
}

TEST_CASE_FIXTURE(Desk, "an undone prefab.create leaves the scene's files as they were, and redo places it again") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "parent", "\"" + lamp + "\"")).ok());
    const auto before = snapshot(folder / "scenes");
    const auto held = hub->hash(scene);
    auto made = call("remy", "prefab.create", "{\"from\": \"" + lamp + "\"}").value();
    const auto prefab = folder / "prefabs" / (made["prefab"].asText() + ".json");
    const auto after = snapshot(folder);
    const auto placed = hub->hash(scene);
    CHECK(files::exists(prefab));
    CHECK_FALSE(files::exists(file(door)));
    CHECK(reloaded(scene) == placed);

    REQUIRE(call("remy", "undo").ok());
    CHECK(snapshot(folder / "scenes") == before);
    CHECK(hub->hash(scene) == held);
    // Another maker may have placed it by now.
    CHECK(files::exists(prefab));
    REQUIRE(call("remy", "redo").ok());
    CHECK(snapshot(folder) == after);
    CHECK(hub->hash(scene) == placed);
    auto logged = call("kit", "changes", R"({"since": 1})").value()["changes"][0];
    CHECK(logged["params"]["id"] == made["prefab"]);
}

TEST_CASE_FIXTURE(Desk, "a maker who replaces another's value on an inner object tells them") {
    auto lid = crate();
    call("remy", "object.set", setting(lid, "light.lumens", "450"));
    auto second = call("otis", "object.set", setting(lid, "light.lumens", "300")).value();
    CHECK(second["replaced"]["by"] == Json("remy"));
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["object"] == Json(lid));
}

TEST_CASE_FIXTURE(Desk, "a set on an inner object stops another maker undoing the create of its instance") {
    const std::string box = "e_222222222222";
    auto lid = crate(box);
    REQUIRE(call("otis", "object.set", setting(lid, "light.lumens", "300")).ok());
    auto refused = call("kit", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().got == lid);
    CHECK(files::exists(file(box)));
}

TEST_CASE_FIXTURE(Desk, "an instance can't take a derived ID that another scene has") {
    const std::string box = "e_222222222222";
    spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
    open();
    addScene("Yard");
    REQUIRE(call("kit", "object.create", "{\"name\": \"First\", \"scene\": \"Yard\", \"id\": \"" + lid(box) + "\"}").ok());
    const auto before = snapshot(folder);
    const auto held = hub->hash(scene);
    auto made = call("remy", "object.create",
                     "{\"name\": \"Crate\", \"scene\": \"Room\", \"prefab\": \"p_222222222222\", \"id\": \"" + box + "\"}");
    REQUIRE_FALSE(made.ok());
    CHECK(made.error().code == "taken");
    CHECK(made.error().got == lid(box));
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 2);
}

TEST_CASE_FIXTURE(Desk, "a prefab can't be made when a file has an ID the instance would give out") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "parent", "\"" + lamp + "\"")).ok());
    const auto copy = orrery::derive(Id::parse(lamp).value(), Id::parse(door).value()).text();
    spill(file(copy), "somebody's own file");
    const auto before = snapshot(folder);
    const auto held = hub->hash(scene);
    CHECK(call("remy", "prefab.create", "{\"from\": \"" + lamp + "\"}").error().code == "taken");
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
}

TEST_CASE_FIXTURE(Desk, "a prefab's ID that a broken file has is taken and the file keeps its bytes") {
    const auto broken = folder / "prefabs" / "p_222222222222.json";
    spill(broken, "{ not json");
    open();
    auto made = call("remy", "prefab.create", "{\"from\": \"" + lamp + "\", \"id\": \"p_222222222222\"}");
    REQUIRE_FALSE(made.ok());
    CHECK(made.error().code == "taken");
    CHECK(made.error().path == "id");
    CHECK(slurp(broken) == "{ not json");
}

TEST_CASE_FIXTURE(Desk, "a prefab too big for its file is refused and nothing changes") {
    open();
    // Each name fits in its object's own file, and the two together don't fit in the prefab's.
    for (const auto& object : {lamp, door}) {
        Json params = Json::Map{{"id", object}, {"path", "name"}, {"value", std::string(orrery::textLimit * 6 / 10, 'x')}};
        REQUIRE(hub->run({"object.set", params, "kit"}).ok());
    }
    REQUIRE(call("kit", "object.set", setting(door, "parent", "\"" + lamp + "\"")).ok());
    const auto held = hub->hash(scene);
    const auto before = snapshot(folder);
    CHECK(call("remy", "prefab.create", "{\"from\": \"" + lamp + "\"}").error().code == "invalid");
    CHECK(hub->hash(scene) == held);
    CHECK(snapshot(folder) == before);
}

TEST_CASE_FIXTURE(Desk, "a refused save during prefab.create leaves no prefab file and nothing changed") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "parent", "\"" + lamp + "\"")).ok());
    const auto before = snapshot(folder);
    const auto held = hub->hash(scene);
    {
        Pin hold(file(lamp));
        CHECK(call("remy", "prefab.create", "{\"from\": \"" + lamp + "\", \"id\": \"p_222222222222\"}").error().code == "busy");
    }
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 1);
    CHECK(hub->problems().empty());
    // The hub didn't keep it either.
    CHECK(call("remy", "object.create", R"({"name": "X", "scene": "Room", "prefab": "p_222222222222"})").error().code == "notFound");
}

TEST_CASE_FIXTURE(Desk, "a save refused on an inner object changes nothing and takes no number") {
    const std::string box = "e_222222222222";
    auto lid = crate(box);
    const auto before = snapshot(folder);
    const auto held = hub->hash(scene);
    {
        Pin hold(file(box));
        CHECK(call("remy", "object.set", setting(lid, "light.lumens", "300")).error().code == "busy");
    }
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 1);
}

TEST_CASE_FIXTURE(Desk, "an instance's file that can't be put back is listed as a problem") {
    const std::string box = "e_222222222222";
    crate(box);
    // As for an ordinary object, the instance can be erased and not written again.
    auto blocked = file(box);
    blocked += ".tmp";
    files::create_directory(blocked);
    {
        // The lamp's file is erased after the crate's.
        Pin hold(file(lamp));
        CHECK_FALSE(call("remy", "object.delete", idOnly(room)).ok());
    }
    REQUIRE(hub->problems().size() == 1);
    CHECK(hub->problems()[0].file == "scenes/" + scene.text() + "/objects/" + box + ".json");
}

TEST_CASE_FIXTURE(Desk, "several makers undoing and redoing at once keep the disk and the log right") {
    bool moves = false;
    SUBCASE("with parents moving") { moves = true; }
    SUBCASE("with nothing moving") {}

    spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
    remember();
    open();
    const auto before = hub->hash(scene);
    constexpr int makers = 5, turns = 60;
    const std::vector<std::string> pool = {room, door, lamp, "e_222222222222", "e_333333333333", "e_444444444444"};
    // The IDs instances give out: of the crate's lid, and of whatever is made into a prefab here.
    std::vector<std::string> lids, copies;
    for (const auto& instance : pool) {
        lids.push_back(lid(instance));
        for (const auto& inner : pool) copies.push_back(orrery::derive(Id::parse(instance).value(), Id::parse(inner).value()).text());
    }

    std::vector<std::future<void>> running;
    for (int maker = 0; maker < makers; maker++)
        running.push_back(std::async(std::launch::async, [&, maker] {
            std::mt19937 random(maker);
            auto name = "maker" + std::to_string(maker);
            auto from = [&](const std::vector<std::string>& some) { return some[random() % some.size()]; };
            auto any = [&] {
                // Half the picks are from the pool, and a quarter each are a crate's lid and an inner object made here.
                const auto which = random() % 4;
                return from(which == 0 ? lids : which == 1 ? copies : pool);
            };
            // One that's there now, as few of the IDs above are at any moment and an inner object has to be hit too.
            auto present = [&] {
                const auto listed = call(name, "object.list").value()["objects"].asList();
                return listed.empty() ? any() : listed[random() % listed.size()]["id"].asText();
            };
            std::vector<std::string> prefabs{"p_222222222222"}; // the crate, and each this maker makes
            for (int turn = 0; turn < turns; turn++) {
                const auto id = any();
                const auto light = "{\"id\": \"" + id + "\", \"component\": \"light\"}";
                // Only an ID from the pool is asked for, so that what it gives out is in copies.
                const auto made = "{\"name\": \"Box\", \"id\": \"" + from(pool) + "\", \"parent\": \"" + any() + "\"";
                // One share for each kind of change, three for undo and one for redo, as undos that meet others' work find faults.
                switch (random() % (moves ? 11 : 10)) {
                case 0:
                    call(name, "object.set", setting(random() % 3 ? present() : id, "light.lumens", std::to_string(random() % 1000)));
                    break;
                case 1:
                    call(name, "object.create", made + "}");
                    break;
                case 2:
                    call(name, "object.create", made + ", \"prefab\": \"" + from(prefabs) + "\"}");
                    break;
                case 3:
                    call(name, random() % 2 ? "object.add" : "object.remove", light);
                    break;
                case 4:
                    call(name, "object.delete", idOnly(id));
                    break;
                case 5: {
                    auto done = call(name, "prefab.create", "{\"from\": \"" + from(pool) + "\"}");
                    if (done.ok()) prefabs.push_back(done.value()["prefab"].asText());
                    break;
                }
                case 6:
                case 7:
                    call(name, "undo");
                    break;
                case 8:
                case 9:
                    call(name, random() % 2 ? "redo" : "undo");
                    break;
                case 10:
                    call(name, "object.set", setting(id, "parent", "\"" + any() + "\""));
                    break;
                }
            }
        }));
    for (auto& each : running) each.get();

    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));

    for (bool undid = true; undid;) {
        undid = false;
        for (int maker = 0; maker < makers; maker++) undid = call("maker" + std::to_string(maker), "undo").ok() || undid;
    }
    for (int maker = 0; maker < makers; maker++) {
        auto left = call("maker" + std::to_string(maker), "undo");
        REQUIRE_FALSE(left.ok());
        CAPTURE(maker);
        CAPTURE(left.error().code);
        CAPTURE(left.error().path);
        CAPTURE(left.error().detail);
        CHECK(left.error().detail == "There's nothing to undo.");
    }
    CHECK(hub->hash(scene) == before);
    CHECK(reloaded(scene) == before);
}

TEST_CASE_FIXTURE(Desk, "nothing goes back under an object that another maker has made again") {
    open();
    const std::string box = "e_222222222222";
    auto lantern = "{\"name\": \"Box\", \"id\": \"" + box + "\", \"parent\": \"" + lamp + "\"}";
    REQUIRE(call("otis", "object.create", lantern).ok());
    REQUIRE(call("kit", "object.delete", idOnly(box)).ok());
    REQUIRE(call("remy", "object.delete", idOnly(lamp)).ok());
    REQUIRE(call("remy", "object.create", "{\"name\": \"Lamp\", \"id\": \"" + lamp + "\", \"parent\": \"" + room + "\"}").ok());
    // Under the new lamp the box would go with Remy's undo of it, which is older work than the lamp.
    auto refused = call("kit", "undo");
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().got == lamp);
    CHECK(refused.error().detail.find("remy") == 0);
    REQUIRE(call("remy", "undo").ok());
    REQUIRE(call("remy", "undo").ok());
    CHECK(call("kit", "undo").ok());
    CHECK(files::exists(file(box)));
}

namespace {

struct Described {
    orrery::Schema schema;
    orrery::Migrations migrations;
    Described() { orrery::builtin(schema); }

    orrery::Result<Json> describe(const std::string& params) {
        return Hub::describe(orrery::Commands(schema, migrations), orrery::parse(params).value());
    }
};

} // namespace

TEST_CASE_FIXTURE(Described, "describe lists the hub's methods beside the world's") {
    auto all = describe("{}").value();
    for (auto name : {"changes", "notices", "redo", "scene.create", "scene.list", "status", "undo", "object.set"})
        CHECK_MESSAGE(all["methods"][name].isText(), name);
    CHECK(all["components"] == Json(Json::List{"camera", "light", "mesh", "transform"}));
}

TEST_CASE_FIXTURE(Described, "describe gives a method's params, the scene one included") {
    CHECK(describe(R"({"method": "object.create"})").value()["scene"].isText());
    CHECK(describe(R"({"method": "object.create"})").value()["name"].isText());
    CHECK(describe(R"({"method": "object.list"})").value()["scene"].isText());
    CHECK(describe(R"({"method": "changes"})").value()["since"].isText());
    CHECK(describe(R"({"method": "status"})").value() == Json(Json::Map()));
    CHECK(!describe(R"({"method": "object.set"})").value().has("scene"));
    CHECK(describe(R"({"component": "light"})").value()["fields"].isMap());
}

TEST_CASE_FIXTURE(Described, "describe says where to ask changes from to get no stale notices") {
    auto note = describe("{}").value()["methods"]["changes"].asText();
    CHECK(note.find("from 0") != std::string::npos);
}

TEST_CASE_FIXTURE(Described, "describe refuses a name it doesn't know") {
    for (auto [params, path] : {std::pair{R"({"method": "object.fly"})", "method"}, std::pair{R"({"component": "wings"})", "component"},
                                std::pair{R"({"metod": "status"})", "metod"}}) {
        auto refused = describe(params);
        REQUIRE(!refused.ok());
        CHECK(refused.error().code == "unknown");
        CHECK(refused.error().path == path);
    }
    CHECK(describe(R"({"method": "status", "component": "light"})").error().code == "invalid");
}

TEST_CASE_FIXTURE(Described, "the methods that change the project are told from the ones that only read it") {
    orrery::Commands commands(schema, migrations);
    for (auto name : {"object.create", "object.delete", "object.set", "object.add", "object.remove", "scene.create", "undo", "redo"})
        CHECK_MESSAGE(Hub::writes(commands, name), name);
    for (auto name : {"object.get", "object.list", "scene.list", "status", "changes", "notices", "object.fly"})
        CHECK_MESSAGE(!Hub::writes(commands, name), name);
}


namespace {

// A scene as scene.read gives it to whoever asks.
Json sceneRead(Desk& desk, const std::string& maker, const std::string& scene = "Room") {
    return desk.call(maker, "scene.read", "{\"scene\": \"" + scene + "\"}").value();
}

// The hash of a world filled from what scene.read gave.
std::string rebuilt(const Json& read, const orrery::Schema& schema, const orrery::Migrations& migrations) {
    orrery::World world(schema);
    REQUIRE(orrery::fill(world, read["objects"], migrations).ok());
    return orrery::hex(orrery::hash(world));
}

} // namespace

TEST_CASE_FIXTURE(Desk, "a scene read gives every object and the seq it's true at") {
    open();
    auto read = sceneRead(*this, "kit");
    CHECK(read["id"] == Json(scene.text()));
    CHECK(read["name"] == Json("Room"));
    CHECK(read["seq"] == Json(0));
    CHECK(read["hash"] == Json(orrery::hex(hub->hash(scene))));
    REQUIRE(read["objects"].asMap().size() == 3);

    for (const auto& id : {room, door, lamp}) {
        auto got = call("kit", "object.get", idOnly(id)).value();
        got.erase("id");
        CHECK(read["objects"][id] == got);
    }

    CHECK(sceneRead(*this, "kit", scene.text()) == read);
}

TEST_CASE_FIXTURE(Desk, "a world filled from a read hashes as the read says") {
    open();
    REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", "450")).ok());
    const auto bulb = "{\"name\": \"Bulb\", \"parent\": \"" + lamp + "\"}";
    REQUIRE(call("remy", "object.create", bulb).ok());
    auto read = sceneRead(*this, "kit");
    CHECK(read["seq"] == Json(2));
    CHECK(rebuilt(read, schema, migrations) == read["hash"].asText());
}

TEST_CASE_FIXTURE(Desk, "a scene with a prefab's instance in it reads into the same world") {
    auto top = crate();
    auto read = sceneRead(*this, "kit");
    REQUIRE(read["objects"].has(top));

    for (const auto& [id, object] : read["objects"].asMap()) {
        CHECK_FALSE(object.has("prefab"));
        CHECK_FALSE(object.has("overrides"));
    }

    CHECK(rebuilt(read, schema, migrations) == orrery::hex(hub->hash(scene)));
}

TEST_CASE_FIXTURE(Desk, "a set on an instance's inner object applies to a world filled before it") {
    auto top = crate();
    auto read = sceneRead(*this, "kit");
    orrery::World world(schema);
    REQUIRE(orrery::fill(world, read["objects"], migrations).ok());
    REQUIRE(call("remy", "object.set", setting(top, "light.lumens", "300")).ok());

    // A client has no prefabs to apply a command with.
    orrery::Prefabs none;
    orrery::Commands commands(schema, migrations, none);
    orrery::Random ids(1);
    const auto from = "{\"since\": " + orrery::write(read["seq"]) + "}";
    const auto since = call("kit", "changes", from).value();
    REQUIRE(since["changes"].asList().size() == 1);

    for (const auto& change : since["changes"].asList()) {
        const orrery::Command command{change["method"].asText(), change["params"], change["maker"].asText()};
        REQUIRE(commands.apply(world, command, ids).ok());
    }

    CHECK(orrery::hash(world) == hub->hash(scene));
}

TEST_CASE_FIXTURE(Desk, "a scene read gives an instance as held while its prefab's file is stale") {
    auto top = crate();
    auto before = sceneRead(*this, "kit");

    const auto prefab = folder / "prefabs" / "p_222222222222.json";
    auto changed = slurp(prefab);
    changed.replace(changed.find("\"Lid\""), 5, "\"Top\"");
    spill(prefab, changed);
    hub->outside({prefab});
    const auto set = call("remy", "object.set", setting(top, "light.lumens", "300"));
    REQUIRE(set.error().code == "stale");

    auto read = sceneRead(*this, "kit");
    CHECK(read["objects"] == before["objects"]);
    CHECK(rebuilt(read, schema, migrations) == orrery::hex(hub->hash(scene)));
}

TEST_CASE_FIXTURE(Desk, "a maker who has read the scene replaces a value without a notice") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    sceneRead(*this, "otis");
    auto set = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK_FALSE(set.has("replaced"));
    CHECK(call("remy", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "a maker who read the scene before a value was set is told it replaced it") {
    open();
    sceneRead(*this, "otis");
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    auto set = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(set["replaced"]["by"] == Json("remy"));
    CHECK(call("remy", "notices").value()["notices"].asList().size() == 1);
}

TEST_CASE_FIXTURE(Desk, "reading one scene doesn't count as seeing another") {
    open();
    addScene("Yard");
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    sceneRead(*this, "otis", "Yard");
    auto set = call("otis", "object.set", setting(lamp, "light.lumens", "300")).value();
    CHECK(set["replaced"]["by"] == Json("remy"));
}

TEST_CASE_FIXTURE(Desk, "a scene too large for one answer is refused") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    // Three names of 3 MiB are more than any answer can hold, and make no thousands of files.
    const std::string longName(3 * 1024 * 1024, 'a');

    for (int each = 0; each < 3; each++) {
        const Json named = Json::Map{{"name", longName}, {"scene", "Room"}};
        REQUIRE(hub->run({"object.create", named, "otis"}).ok());
    }

    call("otis", "object.set", setting(lamp, "light.lumens", "300"));
    auto refused = call("remy", "scene.read", R"({"scene": "Room"})");
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "range");
    CHECK(refused.error().path == "scene");
    CHECK_FALSE(refused.error().detail.empty());
    // The notice that was waiting didn't go with the refusal.
    CHECK(call("remy", "notices").value()["notices"].asList().size() == 1);
}

TEST_CASE_FIXTURE(Desk, "reading a scene changes no file and no seq") {
    open();
    auto before = snapshot(folder);
    auto held = hub->hash(scene);
    sceneRead(*this, "kit");
    CHECK(snapshot(folder) == before);
    CHECK(hub->hash(scene) == held);
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Desk, "a scene that isn't there is refused") {
    open();
    auto refused = call("kit", "scene.read", R"({"scene": "Yard"})");
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "notFound");
    CHECK(refused.error().path == "scene");
    CHECK(call("kit", "scene.read").error().code == "invalid");
}


namespace {

Json::List logged(Desk& desk) { return desk.call("kit", "changes", R"({"since": 0})").value()["changes"].asList(); }

double secondsSince1970() {
    const auto since = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration<double>(since).count();
}

} // namespace

TEST_CASE_FIXTURE(Desk, "a change says when it was applied") {
    open();
    const double before = secondsSince1970();
    REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", "450")).ok());
    const double after = secondsSince1970();

    const auto log = logged(*this);
    REQUIRE(log.size() == 1);
    CHECK(log[0]["at"].asNumber() >= before);
    CHECK(log[0]["at"].asNumber() <= after);
    CHECK_FALSE(log[0].has("replaced"));
}

TEST_CASE_FIXTURE(Desk, "a set that replaced a value says whose it was") {
    open();
    call("wren", "object.set", setting(lamp, "light.lumens", "300"));
    auto set = call("otis", "object.set", setting(lamp, "light.lumens", "500")).value();

    const auto log = logged(*this);
    const Json lumens = Json::Map{{"by", "wren"}, {"object", lamp}, {"path", "light.lumens"}, {"value", 300.0}};
    CHECK(log[1]["replaced"] == Json(Json::List{lumens}));
    CHECK_FALSE(log[0].has("replaced"));
    // The set's own maker is given the one value, as before.
    CHECK(set["replaced"] == Json(Json::Map{{"by", "wren"}, {"value", 300.0}}));
}

TEST_CASE_FIXTURE(Desk, "a delete that took two makers' values names them both") {
    open();
    // Listed by object, so the door comes first though the lamp was written first.
    call("wren", "object.set", setting(lamp, "light.lumens", "300"));
    call("remy", "object.set", setting(door, "name", "\"Gate\""));
    auto deleted = call("otis", "object.delete", idOnly(room)).value();
    CHECK_FALSE(deleted.has("replaced"));

    const Json gate = Json::Map{{"by", "remy"}, {"object", door}, {"path", "name"}, {"value", "Gate"}};
    const Json lumens = Json::Map{{"by", "wren"}, {"object", lamp}, {"path", "light.lumens"}, {"value", 300.0}};
    CHECK(logged(*this)[2]["replaced"] == Json(Json::List{gate, lumens}));
}

TEST_CASE_FIXTURE(Desk, "a delete that took two values from one maker lists both, by path") {
    open();
    call("wren", "object.set", setting(lamp, "name", "\"Torch\""));
    call("wren", "object.set", setting(lamp, "light.lumens", "300"));
    REQUIRE(call("otis", "object.delete", idOnly(lamp)).ok());

    const Json lumens = Json::Map{{"by", "wren"}, {"object", lamp}, {"path", "light.lumens"}, {"value", 300.0}};
    const Json torch = Json::Map{{"by", "wren"}, {"object", lamp}, {"path", "name"}, {"value", "Torch"}};
    CHECK(logged(*this)[2]["replaced"] == Json(Json::List{lumens, torch}));
}

TEST_CASE_FIXTURE(Desk, "a remove names the maker whose value it took") {
    open();
    call("wren", "object.set", setting(lamp, "light.lumens", "300"));
    const auto light = "{\"id\": \"" + lamp + "\", \"component\": \"light\"}";
    auto removed = call("otis", "object.remove", light).value();
    CHECK_FALSE(removed.has("replaced"));

    const Json lumens = Json::Map{{"by", "wren"}, {"object", lamp}, {"path", "light.lumens"}, {"value", 300.0}};
    CHECK(logged(*this)[1]["replaced"] == Json(Json::List{lumens}));
}

TEST_CASE_FIXTURE(Desk, "an edit from outside says whose value it took, and is named in turn") {
    open();
    call("wren", "object.set", setting(lamp, "light.lumens", "300"));
    auto text = slurp(file(lamp));
    text.replace(text.find("300.0"), 5, "450.0");
    spill(file(lamp), text);
    hub->outside({file(lamp)});
    call("remy", "object.set", setting(lamp, "light.lumens", "500"));

    const auto log = logged(*this);
    REQUIRE(log.size() == 3);
    CHECK(log[1]["maker"] == Json("outside"));
    const Json wrens = Json::Map{{"by", "wren"}, {"object", lamp}, {"path", "light.lumens"}, {"value", 300.0}};
    const Json outsides = Json::Map{{"by", "outside"}, {"object", lamp}, {"path", "light.lumens"}, {"value", 450.0}};
    CHECK(log[1]["replaced"] == Json(Json::List{wrens}));
    CHECK(log[2]["replaced"] == Json(Json::List{outsides}));
}


namespace {

constexpr size_t mib = 1024 * 1024;

// A value for a set, this long and told apart by its letter.
std::string quoted(char letter, size_t length) { return "\"" + std::string(length, letter) + "\""; }

// The bytes of an answer as the server sends it.
size_t sent(const Json& result) { return orrery::write(Json::Map{{"jsonrpc", "2.0"}, {"id", 1}, {"result", result}}).size(); }

orrery::Result<Json> changesSince(Desk& desk, const std::string& maker, const Json& since) {
    return desk.hub->run({"changes", Json::Map{{"since", since}}, maker});
}

} // namespace

TEST_CASE_FIXTURE(Desk, "a list too long for one answer comes in parts, each change once, with the notice") {
    open();
    call("ada", "object.set", setting(lamp, "light.lumens", "450"));
    call("bob", "object.set", setting(lamp, "light.lumens", "300"));
    for (char letter : {'a', 'b', 'c', 'd', 'e'}) {
        REQUIRE(call("bob", "object.set", setting(door, "name", quoted(letter, 3 * mib))).ok());
    }

    Json answer = changesSince(*this, "ada", 0).value();
    CHECK(answer["more"] == Json(true));
    CHECK(answer["notices"].asList().size() == 1);

    std::vector<int64_t> seqs;
    while (true) {
        CHECK(sent(answer) <= orrery::textLimit);
        REQUIRE_FALSE(answer["changes"].asList().empty());
        CHECK(answer["seq"] == answer["changes"].asList().back()["seq"]);
        for (const auto& change : answer["changes"].asList()) {
            seqs.push_back(change["seq"].asInt());
        }

        if (!answer.has("more")) {
            break;
        }

        answer = changesSince(*this, "ada", answer["seq"]).value();
    }

    CHECK(seqs == std::vector<int64_t>{1, 2, 3, 4, 5, 6, 7});
}

TEST_CASE_FIXTURE(Desk, "writing over a value in the part not yet given tells its maker") {
    open();
    for (char letter : {'a', 'b', 'c'}) {
        REQUIRE(call("bob", "object.set", setting(door, "name", quoted(letter, 3 * mib))).ok());
    }
    call("bob", "object.set", setting(lamp, "light.lumens", "300"));

    CHECK(changesSince(*this, "ada", 0).value()["seq"] == Json(2));
    CHECK(call("ada", "object.set", setting(lamp, "light.lumens", "450")).value()["replaced"]["by"] == Json("bob"));
    auto told = call("bob", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["path"] == Json("light.lumens"));
}

TEST_CASE_FIXTURE(Desk, "a change too big for any answer is refused as stale and takes no notices") {
    open();
    call("ada", "object.set", setting(lamp, "name", quoted('a', 4 * mib)));
    // The change holds both names, which together are over the limit.
    REQUIRE(call("bob", "object.set", setting(lamp, "name", quoted('b', 9 * mib / 2))).ok());

    auto refused = changesSince(*this, "ada", 1);
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "stale");
    CHECK(refused.error().path == "since");
    CHECK(call("ada", "notices").value()["notices"].asList().size() == 1);

    call("bob", "object.set", setting(lamp, "name", "\"Lamp\""));
    auto seq = sceneRead(*this, "ada")["seq"];
    CHECK(changesSince(*this, "ada", seq).value()["changes"] == Json(Json::List{}));
}

TEST_CASE_FIXTURE(Desk, "notices past an answer's room come with later answers, oldest first") {
    open();
    // Each notice holds two of these, and an answer has room for one such notice.
    const std::vector<std::string> objects = {room, door, lamp};
    for (const auto& object : objects) {
        call("ada", "object.set", setting(object, "name", quoted('a', 5 * mib / 2)));
    }
    for (const auto& object : objects) {
        REQUIRE(call("bob", "object.set", setting(object, "name", quoted('b', 5 * mib / 2))).ok());
    }

    for (const auto& object : objects) {
        auto answer = call("ada", "status").value();
        CHECK(sent(answer) <= orrery::textLimit);
        REQUIRE(answer["notices"].asList().size() == 1);
        CHECK(answer["notices"][0]["object"] == Json(object));
        CHECK(answer["notices"][0].has("yours"));
        CHECK(answer["notices"][0].has("theirs"));
    }
    CHECK_FALSE(call("ada", "status").value().has("notices"));
}

TEST_CASE_FIXTURE(Desk, "a short answer carries a 100 KB notice whole") {
    open();
    call("ada", "object.set", setting(room, "name", quoted('a', 50 * 1024)));
    call("bob", "object.set", setting(room, "name", quoted('b', 50 * 1024)));

    auto told = call("ada", "status").value()["notices"].asList();

    REQUIRE(told.size() == 1);
    CHECK(told[0].has("yours"));
    CHECK(told[0].has("theirs"));
    CHECK_FALSE(told[0].has("big"));
}

TEST_CASE_FIXTURE(Desk, "a nearly full list of changes cuts a notice it has no room for") {
    open();
    call("ada", "object.set", setting(room, "name", quoted('a', 50 * 1024)));
    call("bob", "object.set", setting(room, "name", quoted('b', 50 * 1024)));
    // The first of these all but fills a list, leaving under 100 KB, and the second doesn't fit.
    REQUIRE(call("bob", "object.set", setting(door, "name", quoted('c', orrery::textLimit - 80 * 1024))).ok());
    REQUIRE(call("bob", "object.set", setting(door, "name", quoted('d', 50 * 1024))).ok());

    auto answer = changesSince(*this, "ada", 2).value();

    CHECK(answer["more"] == Json(true));
    CHECK(answer["seq"] == Json(3));
    CHECK(sent(answer) <= orrery::textLimit);
    REQUIRE(answer["notices"].asList().size() == 1);
    CHECK(answer["notices"][0]["big"] == Json(true));
    CHECK_FALSE(answer["notices"][0].has("yours"));
}

TEST_CASE_FIXTURE(Desk, "a notice too big for its answer comes without values, ahead of the rest") {
    open();
    const std::vector<std::pair<std::string, size_t>> sizes = {{room, 5 * mib}, {door, 5 * mib / 2}, {lamp, 5 * mib / 2}};
    for (const auto& [object, size] : sizes) {
        call("ada", "object.set", setting(object, "name", quoted('a', size)));
    }
    for (const auto& [object, size] : sizes) {
        REQUIRE(call("bob", "object.set", setting(object, "name", quoted('b', size))).ok());
    }

    auto first = call("ada", "notices").value();
    CHECK(sent(first) <= orrery::textLimit);
    REQUIRE(first["notices"].asList().size() == 2);
    const Json& brief = first["notices"][0];
    CHECK(brief["big"] == Json(true));
    CHECK_FALSE(brief.has("yours"));
    CHECK_FALSE(brief.has("theirs"));
    CHECK(brief["object"] == Json(room));
    CHECK(brief["path"] == Json("name"));
    CHECK(brief["by"] == Json("bob"));
    CHECK(brief["seq"] == Json(4));
    CHECK(first["notices"][1]["object"] == Json(door));
    CHECK(first["notices"][1].has("yours"));

    auto second = call("ada", "notices").value()["notices"].asList();
    REQUIRE(second.size() == 1);
    CHECK(second[0]["object"] == Json(lamp));
}

TEST_CASE("an item is measured as the bytes it adds to a list in a reply") {
    const Json item = Json::Map{{"seq", 1}, {"params", Json::Map{{"path", "name"}, {"value", Json::List{"a", "b"}}}}};
    auto reply = [](Json::List list) { return orrery::write(Json::Map{{"result", Json::Map{{"changes", std::move(list)}}}}).size(); };
    CHECK(reply({item, item}) - reply({item}) == orrery::sentSize(item));
}

TEST_CASE("a list that stops short of what a maker saw before leaves what's between to be told") {
    orrery::Notices notices;
    const Id object = Id::parse(lamp).value();
    notices.wrote({{object, "name"}}, "bob", 4);
    notices.saw("kit", 3, 5);
    notices.saw("kit", 0, 2);
    CHECK(notices.losers(object, "name", "kit").size() == 1);
}

TEST_CASE("an object got after where a list stopped stays seen") {
    orrery::Notices notices;
    const Id object = Id::parse(lamp).value();
    notices.wrote({{object, "name"}}, "bob", 4);
    notices.saw("kit", object, 4);
    notices.saw("kit", 0, 2);
    CHECK(notices.losers(object, "name", "kit").empty());
}


namespace {

// The name a hub gives beside its seq.
std::string hubName(Desk& desk) { return desk.call("remy", "status").value()["hub"].asText(); }

// What changes is asked by a client that last heard from the hub of that name.
std::string following(int since, const std::string& hub) { return "{\"since\": " + std::to_string(since) + ", \"hub\": \"" + hub + "\"}"; }

} // namespace

TEST_CASE_FIXTURE(Desk, "a seq from a hub that has stopped is refused and a read catches up") {
    open();
    for (int lumens = 101; lumens <= 105; lumens++) {
        REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", std::to_string(lumens))).ok());
    }
    const auto before = call("kit", "changes", R"({"since": 0})").value();
    REQUIRE(before["seq"] == Json(5));
    const auto old = before["hub"].asText();

    open();
    for (int lumens = 201; lumens <= 208; lumens++) {
        REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", std::to_string(lumens))).ok());
    }
    const auto running = hubName(*this);
    REQUIRE(running != old);

    // An error has no room for changes, and none of its words may hand over the running hub's name.
    auto refused = call("kit", "changes", following(5, old));
    REQUIRE_FALSE(refused.ok());
    const auto& error = refused.error();
    CHECK(error.code == "stale");
    CHECK(error.path == "hub");
    CHECK(error.want.empty());
    CHECK(error.got == old);
    CHECK(error.detail.find(running) == std::string::npos);

    const auto read = sceneRead(*this, "kit");
    CHECK(read["seq"] == Json(8));
    CHECK(read["objects"][lamp]["light"]["lumens"] == Json(208.0));
    REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", "300")).ok());

    auto next = call("kit", "changes", following(8, read["hub"].asText())).value();
    REQUIRE(next["changes"].asList().size() == 1);
    CHECK(next["changes"][0]["seq"] == Json(9));
}

TEST_CASE_FIXTURE(Desk, "another hub's name is refused from 0, and ahead of the hub without waiting") {
    open();
    const auto old = hubName(*this);
    open();

    auto fromStart = call("kit", "changes", following(0, old));
    REQUIRE_FALSE(fromStart.ok());
    CHECK(fromStart.error().code == "stale");
    CHECK(fromStart.error().path == "hub");

    const auto start = orrery::platform::now();
    auto ahead = call("kit", "changes", "{\"since\": 9, \"wait\": 10000, \"hub\": \"" + old + "\"}");
    CHECK(ahead.error().code == "stale");
    CHECK(ahead.error().path == "hub");
    CHECK(orrery::platform::now() - start < 5);

    auto number = call("kit", "changes", R"({"since": 0, "hub": 12})");
    CHECK(number.error().code == "invalid");
    CHECK(number.error().path == "hub");
}

TEST_CASE_FIXTURE(Desk, "a call refused for its hub takes no notices and marks nothing as seen") {
    open();
    const auto old = hubName(*this);
    open();
    REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", "450")).ok());
    REQUIRE(call("remy", "object.set", setting(lamp, "name", "\"Torch\"")).ok());
    // Last, as a notice leaves with the next answer its maker gets.
    REQUIRE(call("otis", "object.set", setting(lamp, "light.lumens", "300")).ok());

    CHECK_FALSE(call("remy", "changes", following(0, old)).ok());
    CHECK_FALSE(call("kit", "changes", following(0, old)).ok());

    CHECK(call("remy", "notices").value()["notices"].asList().size() == 1);
    auto renamed = call("kit", "object.set", setting(lamp, "name", "\"Beacon\"")).value();
    CHECK(renamed["replaced"]["by"] == Json("remy"));
}

TEST_CASE_FIXTURE(Desk, "a hub gives one name, and it reads as text on a command line") {
    open();
    const auto name = hubName(*this);
    CHECK(sceneRead(*this, "kit")["hub"] == Json(name));
    CHECK(call("kit", "changes", following(0, name)).value()["hub"] == Json(name));
    CHECK(name.starts_with("hub_"));
    CHECK_FALSE(orrery::parse(name).ok());
    CHECK_FALSE(Id::parse(name).ok());
}

namespace {

// What presence.list says of one maker, and null when it isn't listed.
Json whereabouts(Desk& desk, const std::string& maker) { return desk.call("kit", "presence.list").value()["makers"][maker]; }

const std::string view = R"({"centre": [1, 2, 3], "distance": 5, "turn": 0, "tilt": 30, "angle": 60})";

} // namespace

TEST_CASE_FIXTURE(Desk, "telling where you are takes no seq and writes no file") {
    open();
    REQUIRE(call("remy", "object.set", setting(lamp, "light.lumens", "450")).ok());
    const auto seq = hub->seq();
    const auto folderBefore = snapshot(folder);
    const auto changes = call("kit", "changes", R"({"since": 0})").value()["changes"];
    const auto hash = hub->hash(scene);

    CHECK(call("alex", "presence.join").ok());
    CHECK(call("alex", "presence.tell", "{\"scene\": \"Room\", \"camera\": " + view + "}").ok());
    CHECK(call("alex", "presence.say", R"({"text": "looking round"})").ok());
    CHECK(call("alex", "presence.list").ok());
    CHECK(call("alex", "object.get", idOnly(door)).ok());

    CHECK(hub->seq() == seq);
    CHECK(snapshot(folder) == folderBefore);
    CHECK(call("kit", "changes", R"({"since": 0})").value()["changes"] == changes);
    CHECK(hub->hash(scene) == hash);
}

TEST_CASE_FIXTURE(Desk, "an agent sits at what it last read or changed") {
    open();
    REQUIRE(call("otis", "object.get", idOnly(lamp)).ok());
    REQUIRE(call("otis", "object.set", setting(door, "name", "\"Gate\"")).ok());

    const auto otis = whereabouts(*this, "otis");
    CHECK(otis["trail"] == Json(Json::List{door, lamp}));
    CHECK(otis["scene"] == Json(scene.text()));
    CHECK_FALSE(otis.has("camera"));

    // The new object is the newest, ahead of the parent it was put under.
    const auto made = call("otis", "object.create", "{\"name\": \"Box\", \"parent\": \"" + room + "\"}");
    const auto box = made.value()["id"];
    CHECK(whereabouts(*this, "otis")["trail"] == Json(Json::List{box, room, door, lamp}));
    REQUIRE(call("otis", "object.list", "{\"under\": \"" + door + "\"}").ok());
    CHECK(whereabouts(*this, "otis")["trail"] == Json(Json::List{door, box, room, lamp}));
}

TEST_CASE_FIXTURE(Desk, "a refused command moves nobody's trail") {
    open();
    REQUIRE(call("otis", "object.get", idOnly(lamp)).ok());

    CHECK_FALSE(call("otis", "object.set", setting(door, "light.lumens", "-1")).ok());
    CHECK_FALSE(call("otis", "object.create", "{\"parent\": \"" + door + "\"}").ok());
    CHECK_FALSE(call("remy", "object.set", setting(door, "name", "7")).ok());

    CHECK(whereabouts(*this, "otis")["trail"] == Json(Json::List{lamp}));
    CHECK(whereabouts(*this, "remy").isNull());
}

TEST_CASE_FIXTURE(Desk, "somebody who only follows changes isn't listed") {
    open();
    REQUIRE(call("remy", "scene.list").ok());
    REQUIRE(call("remy", "scene.read", R"({"scene": "Room"})").ok());
    REQUIRE(call("remy", "status").ok());
    REQUIRE(call("remy", "changes", R"({"since": 0})").ok());
    REQUIRE(call("remy", "notices").ok());
    REQUIRE(call("remy", "object.list").ok());

    CHECK(call("kit", "presence.list").value()["makers"] == Json(Json::Map{}));
}

TEST_CASE_FIXTURE(Desk, "an undo or a redo puts its maker at the object it changed") {
    open();
    REQUIRE(call("otis", "object.delete", idOnly(room)).ok());
    REQUIRE(call("otis", "undo").ok());
    // The room's children came back too, and the room is what the command was about.
    CHECK(whereabouts(*this, "otis")["trail"] == Json(Json::List{room}));

    REQUIRE(call("otis", "object.set", setting(lamp, "name", "\"Torch\"")).ok());
    REQUIRE(call("otis", "object.get", idOnly(door)).ok());
    REQUIRE(call("otis", "undo").ok());
    CHECK(whereabouts(*this, "otis")["trail"] == Json(Json::List{lamp, door, room}));

    REQUIRE(call("otis", "object.get", idOnly(door)).ok());
    REQUIRE(call("otis", "redo").ok());
    CHECK(whereabouts(*this, "otis")["trail"] == Json(Json::List{lamp, door, room}));
}

TEST_CASE_FIXTURE(Desk, "a join under a name that's taken leaves that maker's notices") {
    open();
    REQUIRE(call("alex", "object.set", setting(lamp, "light.lumens", "450")).ok());
    REQUIRE(call("remy", "object.delete", idOnly(lamp)).ok());

    // alex has just written and has no camera, so the name is an agent's and the editor gets another.
    const auto second = call("alex", "presence.join").value();
    CHECK(second["maker"] == Json("alex 2"));
    CHECK(second["slot"] == Json(2));
    CHECK_FALSE(second.has("notices"));

    CHECK(call("alex", "presence.tell").value()["notices"].asList().size() == 1);
}

namespace {

// The titles of every change, in the order they went in.
std::vector<std::string> titles(Desk& desk) {
    std::vector<std::string> found;
    for (const auto& change : logged(desk)) {
        found.push_back(change["title"].asText());
    }

    return found;
}

// What history says is next for a maker: the undo's title, then the redo's.
std::vector<std::string> next(Desk& desk, const std::string& maker) {
    const auto history = desk.call(maker, "history").value();
    return {history["undo"].asText(), history["redo"].asText()};
}

} // namespace

TEST_CASE_FIXTURE(Desk, "every change has its title, a delete's with the name the object had") {
    open();
    call("remy", "object.set", setting(lamp, "name", "\"Torch\""));
    call("remy", "object.delete", idOnly(lamp));
    call("remy", "undo");
    call("remy", "undo");
    addScene("Yard");

    CHECK(titles(*this) == std::vector<std::string>{"Rename Lamp", "Delete Torch", "Create Torch", "Rename Torch", "Create scene Yard"});
}

TEST_CASE_FIXTURE(Desk, "commands that go in as one are each named from the world before them") {
    const std::string box = "e_222222222222";
    const auto inner = crate(box);
    REQUIRE(call("remy", "object.set", setting(inner, "light.lumens", "300")).ok());
    REQUIRE(call("remy", "object.delete", idOnly(box)).ok());
    REQUIRE(call("remy", "undo").ok());

    // The last is a set on the lid, which is there only once the create before it has gone in.
    const auto all = titles(*this);
    CHECK(std::vector<std::string>(all.end() - 2, all.end()) == std::vector<std::string>{"Create Crate", "Set Lid light.lumens"});
    CHECK(next(*this, "remy")[1] == "Delete Crate");
}

TEST_CASE_FIXTURE(Desk, "history is empty text for a maker who has done nothing") {
    open();
    call("remy", "object.set", setting(lamp, "name", "\"Torch\""));

    const auto history = call("otis", "history").value();
    CHECK(history == Json(Json::Map{{"undo", ""}, {"redo", ""}}));
}

TEST_CASE_FIXTURE(Desk, "an undone delete's redo keeps its name") {
    open();
    call("remy", "object.delete", idOnly(lamp));
    CHECK(next(*this, "remy") == std::vector<std::string>{"Delete Lamp", ""});

    call("remy", "undo");
    CHECK(next(*this, "remy") == std::vector<std::string>{"", "Delete Lamp"});

    call("remy", "redo");
    CHECK(next(*this, "remy") == std::vector<std::string>{"Delete Lamp", ""});
}

TEST_CASE_FIXTURE(Desk, "two makers' histories are each their own") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("otis", "object.set", setting(door, "parent", "null"));

    CHECK(next(*this, "remy") == std::vector<std::string>{"Set Lamp light.lumens", ""});
    CHECK(next(*this, "otis") == std::vector<std::string>{"Move Door to the top", ""});
}

TEST_CASE_FIXTURE(Desk, "a selection naming a deleted object is kept without it") {
    open();
    const std::string selection = "{\"selection\": [\"" + door + "\", \"" + lamp + "\"]}";
    REQUIRE(call("remy", "object.delete", idOnly(door)).ok());
    REQUIRE(call("alex", "presence.tell", selection).ok());
    CHECK(whereabouts(*this, "alex")["selection"] == Json(Json::List{lamp}));

    REQUIRE(call("remy", "object.delete", idOnly(lamp)).ok());
    CHECK_FALSE(whereabouts(*this, "alex").has("selection"));
}

TEST_CASE_FIXTURE(Desk, "a saying over 120 characters is refused") {
    open();
    REQUIRE(call("otis", "presence.say", R"({"text": "moving the lamps"})").ok());

    const auto refused = call("otis", "presence.say", "{\"text\": \"" + std::string(121, 'a') + "\"}");
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "range");
    CHECK(refused.error().path == "text");
    CHECK(whereabouts(*this, "otis")["saying"] == Json("moving the lamps"));

    REQUIRE(call("otis", "presence.say", R"({"text": ""})").ok());
    CHECK_FALSE(whereabouts(*this, "otis").has("saying"));
}

TEST_CASE_FIXTURE(Desk, "a camera with a part missing is refused") {
    open();
    for (const char* camera : {R"({"centre": [1, 2, 3], "distance": 5, "turn": 0, "tilt": 30})",
                               R"({"centre": [1, 2], "distance": 5, "turn": 0, "tilt": 30, "angle": 60})",
                               R"({"centre": [1, 2, 3], "distance": "5", "turn": 0, "tilt": 30, "angle": 60})",
                               R"({"centre": [1, 2, 3], "distance": 5, "turn": 0, "tilt": 30, "angle": 60, "roll": 0})"}) {
        CAPTURE(camera);
        const auto refused = call("alex", "presence.tell", std::string("{\"camera\": ") + camera + "}");
        REQUIRE_FALSE(refused.ok());
        CHECK(refused.error().code == "mismatch");
        CHECK(refused.error().path == "camera");
    }
    CHECK(whereabouts(*this, "alex").isNull());
}

TEST_CASE_FIXTURE(Desk, "a tell that's refused leaves the last one standing") {
    open();
    const std::string selection = "\"selection\": [\"" + lamp + "\"]";
    REQUIRE(call("alex", "presence.tell", "{\"scene\": \"Room\", \"camera\": " + view + ", " + selection + "}").ok());

    CHECK(call("alex", "presence.tell", R"({"scene": "Yard"})").error().code == "notFound");
    CHECK(call("alex", "presence.tell", R"({"selection": ["door"]})").error().code == "invalid");

    const auto alex = whereabouts(*this, "alex");
    CHECK(alex["scene"] == Json(scene.text()));
    CHECK(alex["camera"] == orrery::parse(view).value());
    CHECK(alex["selection"] == Json(Json::List{lamp}));
}

TEST_CASE_FIXTURE(Desk, "a tell gives everybody but the asker, and leaves nothing of the last one") {
    open();
    REQUIRE(call("otis", "presence.say", R"({"text": "moving the lamps"})").ok());
    REQUIRE(call("alex", "presence.tell", "{\"scene\": \"Room\", \"camera\": " + view + "}").ok());

    const auto others = call("alex", "presence.tell").value()["makers"];
    CHECK(others.asMap().size() == 1);
    CHECK(others["otis"]["saying"] == Json("moving the lamps"));

    const auto alex = whereabouts(*this, "alex");
    CHECK_FALSE(alex.has("scene"));
    CHECK_FALSE(alex.has("camera"));
}

namespace {

// The params with a step named in them.
std::string stepped(const std::string& params, const std::string& step = "drag") {
    return "{\"step\": \"" + step + "\", " + params.substr(1);
}

std::string lumens(int value) { return setting(lamp, "light.lumens", std::to_string(value)); }

} // namespace

TEST_CASE_FIXTURE(Desk, "three hundred sets under one step undo as one") {
    open();
    REQUIRE(call("remy", "object.set", setting(door, "name", "\"Gate\"")).ok());
    for (int each = 1; each <= 300; each++) {
        REQUIRE(call("remy", "object.set", stepped(lumens(each))).ok());
    }

    REQUIRE(call("remy", "undo").ok());

    CHECK(hub->seq() == 302);                        // one command took the whole drag back
    CHECK(value(lamp, "light", "lumens") == Json()); // left out at its default, 800
    CHECK(next(*this, "remy")[0] == "Rename Door");
}

TEST_CASE_FIXTURE(Desk, "redo after undoing a step puts the last value back") {
    open();
    call("remy", "object.set", stepped(lumens(100)));
    call("remy", "object.set", stepped(lumens(200)));
    REQUIRE(call("remy", "undo").ok());
    CHECK(value(lamp, "light", "lumens") == Json()); // left out at its default, 800

    REQUIRE(call("remy", "redo").ok());

    CHECK(value(lamp, "light", "lumens") == Json(200.0));
}

TEST_CASE_FIXTURE(Desk, "a command with no step between two with the same step starts a new entry") {
    open();
    call("remy", "object.set", stepped(lumens(100)));
    call("remy", "object.set", setting(door, "name", "\"Gate\""));
    call("remy", "object.set", stepped(lumens(200)));

    REQUIRE(call("remy", "undo").ok());

    CHECK(value(lamp, "light", "lumens") == Json(100.0));
    CHECK(next(*this, "remy")[0] == "Rename Door");
}

TEST_CASE_FIXTURE(Desk, "another maker's write after a drag makes its undo a conflict") {
    open();
    call("remy", "object.set", stepped(lumens(100)));
    call("remy", "object.set", stepped(lumens(200)));
    call("otis", "object.set", lumens(300));

    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
}

TEST_CASE_FIXTURE(Desk, "a drag that goes on over another maker's write leaves their value") {
    open();
    call("remy", "object.set", stepped(lumens(100)));
    call("otis", "object.set", lumens(200));
    call("remy", "object.set", stepped(lumens(300)));

    REQUIRE(call("remy", "undo").ok());
    CHECK(value(lamp, "light", "lumens") == Json(200.0));

    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(value(lamp, "light", "lumens") == Json(200.0));
}

TEST_CASE_FIXTURE(Desk, "two makers using the same step text keep their own entries") {
    open();
    call("remy", "object.set", stepped(lumens(100)));
    call("otis", "object.set", stepped(setting(door, "name", "\"Gate\"")));
    call("remy", "object.set", stepped(lumens(200)));

    REQUIRE(call("remy", "undo").ok());
    CHECK(value(lamp, "light", "lumens") == Json()); // left out at its default, 800
    CHECK(next(*this, "remy")[0] == "");
    CHECK(next(*this, "otis")[0] == "Rename Door");
}

TEST_CASE_FIXTURE(Desk, "undoing a step gives back who had written each value before it") {
    open();
    call("wren", "object.set", lumens(100));
    call("remy", "object.set", stepped(lumens(200)));
    call("remy", "object.set", stepped(lumens(300)));
    call("wren", "notices"); // about the drag
    REQUIRE(call("remy", "undo").ok());

    call("otis", "object.set", lumens(400));

    const auto told = call("wren", "notices").value()["notices"];
    REQUIRE(told.asList().size() == 1);
    CHECK(told[0]["yours"] == Json(100.0));
    CHECK(told[0]["by"] == Json("otis"));
}

TEST_CASE_FIXTURE(Desk, "a step that takes a component off and on gives its values back to their writer") {
    open();
    const auto light = "{\"id\": \"" + lamp + "\", \"component\": \"light\"}";
    call("wren", "object.set", lumens(100));
    REQUIRE(call("remy", "object.remove", stepped(light)).ok());
    REQUIRE(call("remy", "object.add", stepped(light)).ok());
    REQUIRE(call("remy", "object.set", stepped(lumens(200))).ok());
    call("wren", "notices"); // about the drag
    REQUIRE(call("remy", "undo").ok());

    call("otis", "object.set", lumens(400));

    const auto told = call("wren", "notices").value()["notices"];
    REQUIRE(told.asList().size() == 1);
    CHECK(told[0]["yours"] == Json(100.0));
}

TEST_CASE_FIXTURE(Desk, "a step that moves things out of each other's way undoes to where it began") {
    open();
    REQUIRE(call("kit", "object.set", moving(door)).ok());
    REQUIRE(call("kit", "object.set", moving(lamp, door)).ok());
    const auto before = hub->hash(scene);

    REQUIRE(call("remy", "object.set", stepped(moving(door, room))).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(lamp))).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(door, lamp))).ok());

    const auto undone = call("remy", "undo");
    CAPTURE(undone.ok() ? std::string() : undone.error().code);
    REQUIRE(undone.ok());
    CHECK(hub->hash(scene) == before);
}

TEST_CASE_FIXTURE(Desk, "a step's undo that would close a loop halfway is a conflict") {
    const std::string box = "e_222222222222";
    open();
    REQUIRE(call("kit", "object.set", moving(door)).ok());
    REQUIRE(call("kit", "object.create", "{\"name\": \"Box\", \"id\": \"" + box + "\", \"scene\": \"Room\"}").ok());

    REQUIRE(call("remy", "object.set", stepped(moving(door, box))).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(lamp))).ok());

    // With the lamp back under the room and the door still under the box, these two close a loop.
    REQUIRE(call("otis", "object.set", moving(room, door)).ok());
    REQUIRE(call("otis", "object.set", moving(box, lamp)).ok());

    CHECK(call("remy", "undo").error().code == "conflict");
}

TEST_CASE_FIXTURE(Desk, "a step's undo that would loop through its own earlier move is a conflict") {
    const std::string box = "e_222222222222";
    open();
    REQUIRE(call("kit", "object.create", "{\"name\": \"Box\", \"id\": \"" + box + "\", \"scene\": \"Room\"}").ok());
    REQUIRE(call("kit", "object.set", moving(door, box)).ok());

    REQUIRE(call("remy", "object.set", stepped(moving(lamp))).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(door))).ok());
    REQUIRE(call("otis", "object.set", moving(box, lamp)).ok());
    REQUIRE(call("otis", "object.set", moving(room, door)).ok());

    // The door goes back under the box first, and only then does the lamp's way up loop.
    CHECK(call("remy", "undo").error().code == "conflict");
}

TEST_CASE_FIXTURE(Desk, "a parent a step's undo only passes through stops nothing") {
    const std::string box = "e_222222222222";
    open();
    REQUIRE(call("kit", "object.create", "{\"name\": \"Box\", \"id\": \"" + box + "\", \"scene\": \"Room\"}").ok());
    REQUIRE(call("remy", "object.set", stepped(moving(lamp, box))).ok());
    REQUIRE(call("remy", "object.set", stepped(setting(door, "name", "\"Gate\""))).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(lamp))).ok());

    // Otis's undo puts the box under the lamp, where the lamp is only under the box partway.
    REQUIRE(call("otis", "object.set", moving(box, lamp)).ok());
    REQUIRE(call("otis", "object.set", moving(box)).ok());

    CHECK(call("remy", "undo").ok());
    CHECK(call("otis", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "a step that put a lamp in a new box undoes after another maker lit the lamp") {
    const std::string box = "e_222222222222";
    open();
    const auto made = "{\"name\": \"Box\", \"id\": \"" + box + "\", \"scene\": \"Room\"}";
    REQUIRE(call("remy", "object.create", stepped(made)).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(lamp, box))).ok());
    REQUIRE(call("otis", "object.set", lumens(300)).ok());

    // The lamp comes out before the box goes, so nothing of otis's goes with it.
    REQUIRE(call("remy", "undo").ok());

    CHECK(value(lamp, "light", "lumens") == Json(300.0));
    CHECK(call("remy", "object.get", idOnly(box)).error().code == "notFound");
}

TEST_CASE_FIXTURE(Desk, "what another maker put in a step's new box stops its undo") {
    const std::string box = "e_222222222222";
    open();
    const auto made = "{\"name\": \"Box\", \"id\": \"" + box + "\", \"scene\": \"Room\"}";
    REQUIRE(call("remy", "object.create", stepped(made)).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(lamp, box))).ok());
    REQUIRE(call("otis", "object.set", moving(door, box)).ok());

    CHECK(call("remy", "undo").error().code == "conflict");
}

TEST_CASE_FIXTURE(Desk, "a step that goes on in another scene starts a new entry") {
    open();
    addScene("Yard");
    call("remy", "object.set", stepped(lumens(100)));
    REQUIRE(call("remy", "object.create", stepped(R"({"name": "Post", "scene": "Yard"})")).ok());

    REQUIRE(call("remy", "undo").ok());

    CHECK(value(lamp, "light", "lumens") == Json(100.0));
    CHECK(next(*this, "remy")[0] == "Set Lamp light.lumens");
}

TEST_CASE_FIXTURE(Desk, "an undo that would loop another's undo halfway is a conflict") {
    const std::string box = "e_222222222222";
    open();
    REQUIRE(call("kit", "object.create", "{\"name\": \"Box\", \"id\": \"" + box + "\", \"scene\": \"Room\"}").ok());
    REQUIRE(call("kit", "object.set", moving(lamp, door)).ok());
    REQUIRE(call("kit", "object.set", moving(door, box)).ok());
    REQUIRE(call("kit", "object.set", moving(room, lamp)).ok());

    REQUIRE(call("remy", "object.set", stepped(moving(door))).ok());
    REQUIRE(call("remy", "object.set", stepped(moving(room))).ok());
    REQUIRE(call("otis", "object.set", stepped(moving(box, room))).ok());
    REQUIRE(call("otis", "object.set", stepped(moving(lamp))).ok());

    // Otis's undo puts the lamp back before the box comes out from under the room.
    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(call("otis", "undo").ok());
}

TEST_CASE_FIXTURE(Desk, "an undo partway through a drag ends the entry under it too") {
    open();
    call("remy", "object.set", stepped(lumens(100)));
    call("remy", "object.set", stepped(setting(door, "name", "\"Gate\""), "other"));
    REQUIRE(call("remy", "undo").ok());

    call("remy", "object.set", stepped(lumens(200)));
    REQUIRE(call("remy", "undo").ok());

    CHECK(value(lamp, "light", "lumens") == Json(100.0));
}

TEST_CASE_FIXTURE(Desk, "what a redo puts back belongs to no step") {
    open();
    call("remy", "object.set", stepped(lumens(100)));
    REQUIRE(call("remy", "undo").ok());
    REQUIRE(call("remy", "redo").ok());

    call("remy", "object.set", stepped(lumens(200)));
    REQUIRE(call("remy", "undo").ok());

    CHECK(value(lamp, "light", "lumens") == Json(100.0));
}

TEST_CASE_FIXTURE(Desk, "a step that moves three objects is called by their count") {
    open();
    for (const auto& object : {lamp, door, room, lamp}) {
        REQUIRE(call("remy", "object.set", stepped(setting(object, "transform.position", "[1, 2, 3]"))).ok());
    }
    CHECK(next(*this, "remy")[0] == "Move 3 objects");

    REQUIRE(call("remy", "undo").ok());
    CHECK(next(*this, "remy")[1] == "Move 3 objects");

    REQUIRE(call("remy", "redo").ok());
    CHECK(next(*this, "remy")[0] == "Move 3 objects");
}

TEST_CASE_FIXTURE(Desk, "a step that deletes one object counts none of those under it") {
    open();
    REQUIRE(call("remy", "object.delete", stepped(idOnly(room))).ok());

    CHECK(next(*this, "remy")[0] == "Delete Room");
}

TEST_CASE_FIXTURE(Desk, "a step isn't in the log") {
    open();
    call("remy", "object.set", stepped(lumens(100)));

    CHECK(logged(*this)[0]["params"] == orrery::parse(lumens(100)).value());
}

TEST_CASE_FIXTURE(Desk, "a step over 64 characters is refused") {
    open();
    const auto before = hub->hash(scene);

    const auto refused = call("remy", "object.set", stepped(lumens(100), std::string(65, 'a')));
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "range");
    CHECK(refused.error().path == "step");
    CHECK(call("remy", "scene.create", stepped(R"({"name": "Yard"})", std::string(65, 'a'))).error().code == "range");
    CHECK(hub->hash(scene) == before);
    CHECK(hub->seq() == 0);

    // Three bytes each, and it's characters that are counted.
    std::string lamps;
    for (int each = 0; each < 64; each++) {
        lamps += "\xE7\x81\xAF";
    }
    CHECK(call("remy", "object.set", stepped(lumens(100), lamps)).ok());
}

TEST_CASE_FIXTURE(Desk, "a step that isn't text is refused") {
    open();
    for (const char* step : {"7", "null", "[\"drag\"]"}) {
        CAPTURE(step);
        auto params = "{\"step\": " + std::string(step) + ", " + lumens(100).substr(1);
        const auto refused = call("remy", "object.set", params);
        REQUIRE_FALSE(refused.ok());
        CHECK(refused.error().code == "mismatch");
        CHECK(refused.error().path == "step");
    }
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Desk, "an empty step is the same as none") {
    open();
    call("remy", "object.set", stepped(lumens(100), ""));
    call("remy", "object.set", stepped(lumens(200), ""));

    REQUIRE(call("remy", "undo").ok());

    CHECK(value(lamp, "light", "lumens") == Json(100.0));
}

TEST_CASE_FIXTURE(Desk, "a read, an undo and a redo take no step") {
    open();
    call("remy", "object.set", lumens(100));

    CHECK(call("remy", "object.get", stepped(idOnly(lamp))).error().code == "unknown");
    CHECK(call("remy", "undo", R"({"step": "drag"})").error().code == "unknown");
    CHECK(call("remy", "redo", R"({"step": "drag"})").error().code == "unknown");
}

TEST_CASE_FIXTURE(Described, "describe lists step for each method that writes") {
    for (const char* method :
         {"object.create", "object.delete", "object.set", "object.add", "object.remove", "prefab.create", "scene.create"}) {
        CAPTURE(method);
        CHECK(describe("{\"method\": \"" + std::string(method) + "\"}").value()["step"].isText());
    }
    for (const char* method : {"object.get", "object.list", "undo", "redo"}) {
        CAPTURE(method);
        CHECK_FALSE(describe("{\"method\": \"" + std::string(method) + "\"}").value().has("step"));
    }
}

TEST_CASE_FIXTURE(Desk, "moving an object is one change in the log") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[2, 0, 0]")).ok());

    const auto done = call("remy", "object.move", moved(lamp, door)).value();

    CHECK(done["seq"] == Json(2));
    CHECK_FALSE(done.has("replaced"));
    const auto log = call("kit", "changes", R"({"since": 1})").value();
    REQUIRE(log["changes"].asList().size() == 1);
    CHECK(log["changes"][0]["method"] == Json("object.move"));
    CHECK(log["changes"][0]["title"] == Json("Move Lamp under Door"));
    CHECK(reloaded(scene) == hub->hash(scene));
}

TEST_CASE_FIXTURE(Desk, "undoing a move puts back the exact transform it had") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "transform.rotation", "[0, 0.6, 0, 0.8]")).ok());
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[0.1, 0.2, 0.3]")).ok());
    REQUIRE(call("kit", "object.set", setting(lamp, "transform.position", "[0.333333333333, 2, 0]")).ok());
    REQUIRE(call("kit", "object.set", setting(lamp, "transform.rotation", "[0, -0.6, 0, -0.8]")).ok());
    const auto before = slurp(file(lamp));

    REQUIRE(call("remy", "object.move", moved(lamp, door)).ok());
    CHECK(slurp(file(lamp)) != before);
    REQUIRE(call("remy", "undo").ok());

    CHECK(slurp(file(lamp)) == before);
}

TEST_CASE_FIXTURE(Desk, "the log holds the transform the hub worked out") {
    remember();
    open();
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[2, 0, 0]")).ok());
    REQUIRE(call("remy", "object.move", moved(lamp, door)).ok());

    // As a runner does, whose systems have moved the door by themselves before the move arrives.
    orrery::Commands commands(schema, migrations, known);
    orrery::Random ids(1);
    const auto log = call("kit", "changes", R"({"since": 0})").value();
    const auto& changes = log["changes"].asList();
    REQUIRE(commands.apply(replay, {"object.set", changes[0]["params"], "kit"}, ids).ok());
    replay.edit<orrery::Transform>(Id::parse(door).value())->position[2] = 9;
    REQUIRE(commands.apply(replay, {"object.move", changes[1]["params"], "remy"}, ids).ok());

    const auto theirs = replay.get(Id::parse(lamp).value(), "transform", "position").value();
    CHECK(theirs == value(lamp, "transform", "position"));
    CHECK(theirs == Json(Json::List{-2.0, 0.0, 0.0}));
}

TEST_CASE_FIXTURE(Desk, "undoing a move is a conflict once another maker has deleted the old parent") {
    open();
    REQUIRE(call("remy", "object.move", moved(lamp, door)).ok());
    REQUIRE(call("remy", "object.move", moved(lamp)).ok());
    REQUIRE(call("otis", "object.delete", idOnly(door)).ok());

    CHECK(call("remy", "undo").error().code == "conflict");
}

TEST_CASE_FIXTURE(Desk, "an undo that would make a loop with somebody else's move is a conflict") {
    open();
    REQUIRE(call("kit", "object.move", moved(lamp, door)).ok());
    REQUIRE(call("remy", "object.move", moved(lamp)).ok());
    REQUIRE(call("otis", "object.move", moved(door, lamp)).ok());

    CHECK(call("remy", "undo").error().code == "conflict");
}

TEST_CASE_FIXTURE(Desk, "a step of moves whose undo would loop partway is a conflict") {
    const std::string box = "e_222222222222";
    open();
    REQUIRE(call("kit", "object.create", "{\"name\": \"Box\", \"id\": \"" + box + "\", \"scene\": \"Room\"}").ok());
    REQUIRE(call("kit", "object.move", moved(door, box)).ok());

    REQUIRE(call("remy", "object.move", stepped(moved(lamp))).ok());
    REQUIRE(call("remy", "object.move", stepped(moved(door))).ok());
    REQUIRE(call("otis", "object.move", moved(box, lamp)).ok());
    REQUIRE(call("otis", "object.move", moved(room, door)).ok());

    // The door goes back under the box first, and only then does the lamp's way up loop.
    CHECK(call("remy", "undo").error().code == "conflict");
}

TEST_CASE_FIXTURE(Desk, "a move that replaces Wren's position tells Wren") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[2, 0, 0]")).ok());
    REQUIRE(call("wren", "object.set", setting(lamp, "transform.position", "[0, 1, 0]")).ok());

    REQUIRE(call("remy", "object.move", moved(lamp, door)).ok());

    const auto log = call("kit", "changes", R"({"since": 2})").value();
    const auto& replaced = log["changes"][0]["replaced"].asList();
    REQUIRE(replaced.size() == 1);
    CHECK(replaced[0]["by"] == Json("wren"));
    CHECK(replaced[0]["path"] == Json("transform.position"));
    const auto told = call("wren", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["yours"] == Json(Json::List{0.0, 1.0, 0.0}));
}

TEST_CASE_FIXTURE(Desk, "a move that replaces two makers' values tells them and nobody else") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[2, 0, 0]")).ok());
    REQUIRE(call("wren", "object.set", setting(lamp, "transform.position", "[0, 1, 0]")).ok());
    REQUIRE(call("otis", "object.set", setting(lamp, "transform.scale", "[3, 3, 3]")).ok());
    REQUIRE(call("kit", "object.set", setting(lamp, "transform.rotation", "[0, 0.6, 0, 0.8]")).ok());
    REQUIRE(call("kit", "object.set", setting(door, "transform.scale", "[2, 2, 2]")).ok());

    // The door doesn't turn anything, so kit's rotation stays. Wren's position and otis's scale go.
    REQUIRE(call("remy", "object.move", moved(lamp, door)).ok());

    const auto wren = call("wren", "notices").value()["notices"].asList();
    REQUIRE(wren.size() == 1);
    CHECK(wren[0]["path"] == Json("transform.position"));
    const auto otis = call("otis", "notices").value()["notices"].asList();
    REQUIRE(otis.size() == 1);
    CHECK(otis[0]["path"] == Json("transform.scale"));
    CHECK_FALSE(call("kit", "notices").value().has("replaced"));
    CHECK(call("kit", "notices").value()["notices"].asList().empty());
}

TEST_CASE_FIXTURE(Desk, "an undo of a move leaves a rotation somebody else set since") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[2, 0, 0]")).ok());
    REQUIRE(call("remy", "object.move", moved(lamp, door)).ok());
    REQUIRE(call("otis", "object.set", setting(lamp, "transform.rotation", "[0, 0.6, 0, 0.8]")).ok());

    REQUIRE(call("remy", "undo").ok());

    CHECK(value(lamp, "transform", "rotation") == Json(Json::List{0.0, 0.6, 0.0, 0.8}));
    CHECK(value(lamp, "transform", "position").isNull()); // back at the default, which object.get leaves out
}

TEST_CASE_FIXTURE(Desk, "a position set, a move and a position set under one step undo to the same bytes") {
    open();
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[2, 0, 0]")).ok());
    const auto before = snapshot(folder);

    REQUIRE(call("remy", "object.set", stepped(setting(lamp, "transform.position", "[1, 1, 1]"))).ok());
    REQUIRE(call("remy", "object.move", stepped(moved(lamp, door))).ok());
    REQUIRE(call("remy", "object.set", stepped(setting(lamp, "transform.position", "[5, 5, 5]"))).ok());
    REQUIRE(call("remy", "undo").ok());

    CHECK(snapshot(folder) == before);
    CHECK(call("remy", "undo").error().code == "notFound");
}

TEST_CASE_FIXTURE(Desk, "an instance moves, and its undo leaves its file as it was") {
    const std::string box = "e_222222222222";
    crate(box);
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[2, 0, 0]")).ok());
    const auto before = slurp(file(box));

    REQUIRE(call("remy", "object.move", moved(box, door)).ok());
    CHECK(slurp(file(box)) != before);
    REQUIRE(call("remy", "undo").ok());

    CHECK(slurp(file(box)) == before);
}

namespace {

// Commands in each history, and makers taking them.
constexpr int historyLength = 40;
constexpr int historyMakers = 3;
// How many the suite runs. It takes a second or two.
constexpr int histories = 15;

} // namespace

TEST_CASE_FIXTURE(Desk, "steps among several makers' work all undo back to where they began") {
    open();
    REQUIRE(call("kit", "object.add", "{\"id\": \"" + door + "\", \"component\": \"light\"}").ok());
    // Turned and stretched, so that a move under them or of them has a rotation and a scale to work out.
    REQUIRE(call("kit", "object.set", setting(door, "transform.rotation", "[0, 0.6, 0, 0.8]")).ok());
    REQUIRE(call("kit", "object.set", setting(door, "transform.position", "[1, 0, 2]")).ok());
    REQUIRE(call("kit", "object.set", setting(lamp, "transform.rotation", "[0.6, 0, 0, 0.8]")).ok());
    REQUIRE(call("kit", "object.set", setting(lamp, "transform.scale", "[2, 2, 2]")).ok());
    const std::vector<std::string> pool = {room, door, lamp, "e_222222222222", "e_333333333333"};

    for (int seed = 0; seed < histories; seed++) {
        open(); // no stacks from the history before
        const auto before = hub->hash(scene);
        std::mt19937 random(seed);
        std::string told; // the history, to read when it fails
        std::string maker = "maker0", step = "a";

        auto run = [&](const std::string& method, const std::string& params) {
            auto done = call(maker, method, params);
            told += "\n" + maker + " " + method + " " + params + (done.ok() ? "" : " -> " + done.error().code);
            return done;
        };
        auto from = [&] { return pool[random() % pool.size()]; };

        for (int turn = 0; turn < historyLength; turn++) {
            // Mostly the same maker under the same step as before, as a drag is a run of them.
            if (random() % 2) {
                maker = "maker" + std::to_string(random() % historyMakers);
            }
            if (random() % 4 == 0) {
                const char* const steps[] = {"a", "b", ""};
                step = steps[random() % 3];
            }

            const auto id = from();
            const auto light = "{\"id\": \"" + id + "\", \"component\": \"light\"}";
            std::string method, params;
            switch (random() % 14) {
            case 0:
            case 1:
                method = "object.set";
                params = setting(id, "light.lumens", std::to_string(random() % 1000));
                break;
            case 2:
                method = "object.set";
                params = setting(id, "name", "\"Thing " + std::to_string(random() % 10) + "\"");
                break;
            case 3:
            case 4:
            case 5:
                method = "object.set";
                params = moving(id, random() % 3 ? from() : "");
                break;
            case 6:
                method = "object.create";
                params = "{\"name\": \"Box\", \"id\": \"" + id + "\", \"parent\": \"" + from() + "\"}";
                break;
            case 7:
                method = "object.delete";
                params = idOnly(id);
                break;
            case 8:
                method = random() % 2 ? "object.add" : "object.remove";
                params = light;
                break;
            case 9:
            case 10:
                method = "object.move";
                params = moved(id, random() % 3 ? from() : "");
                break;
            default:
                method = random() % 3 ? "undo" : "redo";
                break;
            }

            if (params.empty()) {
                const auto done = run(method, "{}");
                if (!done.ok()) {
                    CAPTURE(seed);
                    CAPTURE(told);
                    REQUIRE((done.error().code == "conflict" || done.error().code == "notFound"));
                }
            } else {
                run(method, step.empty() ? params : stepped(params, step));
            }
        }

        for (bool undid = true; undid;) {
            undid = false;
            for (int each = 0; each < historyMakers; each++) {
                maker = "maker" + std::to_string(each);
                const auto done = run("undo", "{}");
                if (!done.ok()) {
                    CAPTURE(seed);
                    CAPTURE(told);
                    REQUIRE((done.error().code == "conflict" || done.error().code == "notFound"));
                }
                undid = done.ok() || undid;
            }
        }

        CAPTURE(seed);
        for (int each = 0; each < historyMakers; each++) {
            maker = "maker" + std::to_string(each);
            const auto left = run("undo", "{}");
            CAPTURE(told);
            REQUIRE_FALSE(left.ok());
            REQUIRE(left.error().detail == "There's nothing to undo.");
        }
        CAPTURE(told);
        REQUIRE(hub->hash(scene) == before);
        REQUIRE(reloaded(scene) == before);
    }
}
