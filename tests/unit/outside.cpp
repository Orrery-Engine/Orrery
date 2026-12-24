#include "desk.h"

#include "core/platform.h"
#include "project/validate.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <future>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

const std::string first = "e_222222222222", second = "e_333333333333";

// An object's file as the hub would lay it out. extra holds its components, and a parent if it has one.
std::string object(const std::string& id, const std::string& name, Json extra = Json::Map()) {
    extra["id"] = id;
    extra["name"] = name;
    extra["v"] = 1;
    return orrery::write(extra);
}

Json under(const std::string& parent) { return Json::Map{{"parent", parent}}; }

Json lit(double lumens) { return Json::Map{{"light", Json::Map{{"lumens", lumens}}}}; }

// What somebody with a text editor does: the file's own JSON, changed and saved.
template <class Change> void edit(const files::path& file, const Change& change) {
    auto held = orrery::parse(slurp(file)).value();
    change(held);
    spill(file, orrery::write(held));
}

struct Edited : Desk {
    void take(const std::vector<files::path>& changed) { hub->outside(changed); }

    Json got(const std::string& id) { return call("kit", "object.get", idOnly(id)).value(); }
    bool has(const std::string& id) { return call("kit", "object.get", idOnly(id)).ok(); }

    Json::List log() { return call("kit", "changes", R"({"since": 0})").value()["changes"].asList(); }

    // The files listed in problems, from the project's root.
    std::vector<std::string> listed() const {
        std::vector<std::string> found;
        for (const auto& problem : hub->problems()) found.push_back(problem.file);
        return found;
    }

    std::string spelled(const files::path& file) const {
        return orrery::platform::spell(file.lexically_relative(folder).generic_wstring());
    }

    files::path sceneFile(Id in) const { return folder / "scenes" / in.text() / "scene.json"; }

    // Makes a second scene on disk, as a git pull would bring it.
    Id pulled() {
        const Id yard = Id::parse("s_222222222222").value();
        spill(sceneFile(yard), orrery::write(Json::Map{{"id", yard.text()}, {"name", "Yard"}, {"v", 1}}));
        return yard;
    }
};

} // namespace

TEST_CASE_FIXTURE(Edited, "a file edited by hand shows in the hub as a change from outside") {
    remember();
    open();
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 450.0; });
    const auto bytes = slurp(file(lamp));
    take({file(lamp)});
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
    CHECK(log().back()["maker"] == Json("outside"));
    CHECK(slurp(file(lamp)) == bytes);
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "the hub's own writes don't come back as changes from outside") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("remy", "object.delete", idOnly(door)).ok());
    take({file(lamp), file(door)});
    CHECK(hub->seq() == 2);
}

TEST_CASE_FIXTURE(Edited, "a changed layout with the same data takes no number and is listed until it's put right") {
    open();
    const auto ours = slurp(file(lamp));
    spill(file(lamp), ours + "\n");
    take({file(lamp)});
    CHECK(listed() == std::vector<std::string>{spelled(file(lamp))});
    take({file(lamp)});
    CHECK(listed().size() == 1);
    spill(file(lamp), ours);
    take({file(lamp)});
    CHECK(listed().empty());
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Edited, "components added and removed and a field left out are taken in") {
    remember();
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    edit(file(lamp), [](Json& held) {
        held["light"].erase("lumens");
        held.erase("transform");
    });
    spill(file(door), object(door, "Hatch", lit(5)));
    take({file(lamp), file(door)});
    CHECK(value(lamp, "light", "lumens") == Json());
    CHECK_FALSE(got(lamp).has("transform"));
    CHECK(got(door)["name"] == Json("Hatch"));
    CHECK(value(door, "light", "lumens") == Json(5.0));
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "a child's file given ahead of its parent's goes in under it") {
    open();
    // The child's ID sorts first.
    spill(file(first), object(first, "Lid", under(second)));
    spill(file(second), object(second, "Box"));
    take({file(first), file(second)});
    CHECK(got(first)["parent"] == Json(second));
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "a child that arrives a call before its parent gets in once the parent is there") {
    open();
    spill(file(first), object(first, "Lid", under(second)));
    take({file(first)});
    CHECK_FALSE(has(first));
    CHECK(listed() == std::vector<std::string>{spelled(file(first))});
    spill(file(second), object(second, "Box"));
    take({file(second)});
    CHECK(got(first)["parent"] == Json(second));
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "a file moved to another scene in one call moves its object") {
    open();
    const Id yard = pulled();
    // The sample lamp sits under the room, which stays behind.
    edit(file(lamp), [](Json& held) { held.erase("parent"); });
    take({file(lamp)});
    spill(file(lamp, yard), slurp(file(lamp)));
    files::remove(file(lamp));
    take({sceneFile(yard), file(lamp), file(lamp, yard)});
    auto listing = call("kit", "object.list", R"({"scene": "Yard"})").value()["objects"].asList();
    REQUIRE(listing.size() == 1);
    CHECK(listing[0]["id"] == Json(lamp));
    CHECK(listed().empty());
    CHECK(reloaded(yard) == hub->hash(yard));
}

TEST_CASE_FIXTURE(Edited, "a file copied to another scene is taken until the first one goes") {
    open();
    const Id yard = pulled();
    // The sample lamp sits under the room, which stays behind.
    edit(file(lamp), [](Json& held) { held.erase("parent"); });
    take({file(lamp)});
    spill(file(lamp, yard), slurp(file(lamp)));
    take({sceneFile(yard), file(lamp, yard)});
    REQUIRE(hub->problems().size() == 1);
    CHECK(hub->problems()[0].code == "taken");
    CHECK(reloaded(scene) == hub->hash(scene));
    files::remove(file(lamp));
    take({file(lamp)});
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(reloaded(yard) == hub->hash(yard));
}

TEST_CASE_FIXTURE(Edited, "a child moved out from under a parent deleted in the same call survives") {
    open();
    spill(file(first), object(first, "Lid", under(lamp)));
    take({file(first)});
    spill(file(first), object(first, "Lid"));
    files::remove(file(lamp));
    take({file(lamp), file(first)});
    CHECK(has(first));
    CHECK_FALSE(has(lamp));
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "a child that stays under a deleted parent leaves the world and is listed") {
    open();
    spill(file(first), object(first, "Lid", under(lamp)));
    take({file(first)});
    const auto parent = slurp(file(lamp));
    files::remove(file(lamp));
    take({file(lamp)});
    CHECK_FALSE(has(first));
    REQUIRE(hub->problems().size() == 1);
    CHECK(hub->problems()[0].file == spelled(file(first)));
    CHECK(hub->problems()[0].path == "parent");

    spill(file(lamp), parent);
    take({file(lamp)});
    CHECK(got(first)["parent"] == Json(lamp));
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "two objects that swap places as parent and child are both taken in") {
    remember();
    open();
    spill(file(first), object(first, "A"));
    spill(file(second), object(second, "B", under(first)));
    take({file(first), file(second)});
    spill(file(first), object(first, "A", under(second)));
    spill(file(second), object(second, "B"));
    take({file(first), file(second)});
    CHECK(got(first)["parent"] == Json(second));
    CHECK_FALSE(got(second).has("parent"));
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "a broken file is listed, keeps its object and its bytes, and is taken in once fixed") {
    open();
    const auto whole = slurp(file(lamp));
    spill(file(lamp), "<<<<<<< theirs\n");
    take({file(lamp)});
    CHECK(value(lamp, "light", "lumens") == Json());
    CHECK(listed() == std::vector<std::string>{spelled(file(lamp))});
    CHECK(call("remy", "object.set", setting(lamp, "name", "\"Torch\"")).error().code == "busy");
    CHECK(call("remy", "object.delete", idOnly(lamp)).error().code == "busy");
    CHECK(slurp(file(lamp)) == "<<<<<<< theirs\n");
    CHECK(hub->seq() == 0);

    // Put back as it was, which is the bytes the hub last agreed with.
    spill(file(lamp), whole);
    take({});
    CHECK(listed().empty());
    CHECK(call("remy", "object.set", setting(lamp, "name", "\"Torch\"")).ok());
}

TEST_CASE_FIXTURE(Edited, "a file that was broken when the hub opened goes in once fixed") {
    spill(file(first), "{ not json");
    open();
    REQUIRE(listed().size() == 1);
    spill(file(first), object(first, "Box"));
    take({});
    CHECK(has(first));
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "a set is refused as busy after an unseen edit and accepted once it's taken in") {
    open();
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 450.0; });
    const auto bytes = slurp(file(lamp));
    auto refused = call("remy", "object.set", setting(lamp, "name", "\"Torch\""));
    CHECK(refused.error().code == "busy");
    CHECK(slurp(file(lamp)) == bytes);
    CHECK(value(lamp, "light", "lumens") == Json());
    CHECK(hub->seq() == 0);
    take({file(lamp)});
    CHECK(call("remy", "object.set", setting(lamp, "name", "\"Torch\"")).ok());
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
}

TEST_CASE_FIXTURE(Edited, "a set on an object whose file has gone is refused as busy") {
    open();
    files::remove(file(lamp));
    CHECK(call("remy", "object.set", setting(lamp, "name", "\"Torch\"")).error().code == "busy");
    CHECK_FALSE(files::exists(file(lamp)));
}

TEST_CASE_FIXTURE(Edited, "a missing scene.json with every object file gone deletes nothing") {
    open();
    const auto about = slurp(sceneFile(scene));
    const auto before = hub->hash(scene);
    const auto lampFile = slurp(file(lamp));
    files::remove(sceneFile(scene));
    files::remove(file(room));
    files::remove(file(door));
    files::remove(file(lamp));
    take({file(room), file(door), file(lamp)});
    CHECK(hub->hash(scene) == before);
    CHECK(hub->seq() == 0);
    CHECK(listed() == std::vector<std::string>{spelled(sceneFile(scene))});
    hub->rescan();
    CHECK(hub->hash(scene) == before);

    spill(sceneFile(scene), about);
    spill(file(lamp), lampFile);
    take({sceneFile(scene), file(lamp)});
    CHECK(std::ranges::count(listed(), spelled(sceneFile(scene))) == 0);
}

TEST_CASE_FIXTURE(Edited, "an object whose file is still gone when scene.json comes back is deleted then") {
    open();
    const auto about = slurp(sceneFile(scene));
    files::remove(sceneFile(scene));
    files::remove(file(lamp));
    take({file(lamp)});
    REQUIRE(has(lamp));
    spill(sceneFile(scene), about);
    take({sceneFile(scene)});
    CHECK_FALSE(has(lamp));
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "a rescan leaves out a file that's still being written") {
    open();
    const auto text = object(lamp, "Lamp", lit(100000));
    spill(file(lamp), text);
    // A loaded machine can hold the writer up for longer than the pause between the two looks, and then both find the same
    // bytes. A go only counts when no two writes were that far apart, which puts one between the looks.
    bool counted = false;
    for (int go = 0; go < 20 && !counted; go++) {
        const auto before = hub->seq();
        std::atomic<bool> done = false, started = false;
        // New digits over the old ones through one handle, which is quicker than swapping in a whole new file.
        auto writing = std::async(std::launch::async, [&] {
            std::fstream out(file(lamp), std::ios::in | std::ios::out | std::ios::binary);
            double last = orrery::platform::now(), longest = 0;
            for (int lumens = 1; !done; lumens++) {
                out.seekp(static_cast<std::streamoff>(text.find("100000")));
                out << (100000 + lumens % 100000) << std::flush;
                const double at = orrery::platform::now();
                longest = std::max(longest, at - last);
                last = at;
                started = true;
            }
            return std::max(longest, orrery::platform::now() - last);
        });
        while (!started) std::this_thread::yield();
        hub->rescan();
        done = true;
        counted = writing.get() < 0.05;
        if (counted) CHECK(hub->seq() == before);
    }
    CHECK(counted);
}

TEST_CASE_FIXTURE(Edited, "a maker is told about a value an edit from outside replaced") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["yours"] == Json(450.0));
    CHECK(told[0]["theirs"] == Json(300.0));
    CHECK(told[0]["by"] == Json("outside"));
}

TEST_CASE_FIXTURE(Edited, "a maker is told about a value an edit from outside deleted") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    files::remove(file(lamp));
    take({file(lamp)});
    auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["yours"] == Json(450.0));
    CHECK(told[0]["gone"] == Json(true));
    CHECK(told[0]["by"] == Json("outside"));
}

TEST_CASE_FIXTURE(Edited, "a maker who writes over an edit from outside without seeing it is told it replaced outside's") {
    open();
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});
    auto set = call("remy", "object.set", setting(lamp, "light.lumens", "450")).value();
    CHECK(set["replaced"]["by"] == Json("outside"));
    CHECK(set["replaced"]["value"] == Json(300.0));
    CHECK(call("kit", "status").value()["makers"] == Json(Json::List{"kit", "remy"}));
}

TEST_CASE_FIXTURE(Edited, "a command from a maker called outside is refused") {
    open();
    auto refused = call("outside", "undo");
    CHECK(refused.error().code == "invalid");
    CHECK(refused.error().path == "maker");
}

TEST_CASE_FIXTURE(Edited, "an edit from outside stops another maker undoing what it wrote over") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});
    CHECK(call("remy", "undo").error().code == "conflict");
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
}

TEST_CASE_FIXTURE(Edited, "a new scene's files bring the scene and its objects with them") {
    open();
    const Id yard = pulled();
    spill(file(first, yard), object(first, "Tree"));
    // The object's file is given ahead of the scene's, a call early.
    take({file(first, yard)});
    CHECK_FALSE(has(first));
    take({sceneFile(yard)});
    CHECK(has(first));
    CHECK(listed().empty());
    auto changes = log();
    REQUIRE(changes.size() == 2);
    CHECK(changes[0]["method"] == Json("scene.create"));
    CHECK(changes[0]["maker"] == Json("outside"));
    CHECK(changes[0]["params"] == Json(Json::Map{{"id", yard.text()}, {"name", "Yard"}}));
}

TEST_CASE_FIXTURE(Edited, "a scene renamed on disk shows its new name with nothing logged") {
    open();
    edit(sceneFile(scene), [](Json& held) { held["name"] = "Hall"; });
    take({sceneFile(scene)});
    CHECK(call("kit", "scene.list").value()["scenes"][0]["name"] == Json("Hall"));
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Edited, "a settings file is listed while it's broken and not once it's fixed") {
    open();
    const auto settings = folder / "settings" / "simulation.json";
    const auto whole = slurp(settings);
    spill(settings, "{");
    take({settings});
    CHECK(listed() == std::vector<std::string>{"settings/simulation.json"});
    spill(settings, whole);
    take({settings});
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "a prefab's instance from outside is listed and stays out of the world") {
    open();
    spill(file(first), object(first, "Crate", Json::Map{{"prefab", "p_222222222222"}}));
    take({file(first)});
    CHECK_FALSE(has(first));
    REQUIRE(hub->problems().size() == 1);
    CHECK(hub->problems()[0].path == "prefab");
}

TEST_CASE_FIXTURE(Edited, "a rescan leaves what's listed for prefab files as it was") {
    spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
    // The same crate under another name, which only the checks for a prefab's file find fault with.
    spill(folder / "prefabs" / "p_333333333333.json", cratePrefab());
    open();
    const auto before = orrery::listed(hub->problems());
    REQUIRE(hub->problems().size() == 1);

    hub->rescan();

    CHECK(orrery::listed(hub->problems()) == before);
}

TEST_CASE_FIXTURE(Edited, "an instance's file deleted outside takes its inner objects and replays") {
    const std::string box = "e_222222222222";
    spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
    remember();
    const auto inner = crate(box);
    REQUIRE(has(inner));

    files::remove(file(box));
    take({file(box)});

    CHECK_FALSE(has(box));
    CHECK_FALSE(has(inner));
    CHECK(log().back()["maker"] == Json("outside"));
    CHECK(listed().empty());
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "temporary files and the hub's own folder are passed over") {
    open();
    auto temporary = file(first);
    temporary += ".tmp";
    spill(temporary, "half");
    spill(folder / ".orrery" / "hub.json", "{}");
    take({temporary, folder / ".orrery" / "hub.json"});
    CHECK(listed().empty());
    CHECK(hub->seq() == 0);
}

TEST_CASE_FIXTURE(Edited, "a rescan finds changed, new and deleted files that nobody reported") {
    remember();
    open();
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 450.0; });
    spill(file(first), object(first, "Box"));
    files::remove(file(door));
    hub->rescan();
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
    CHECK(has(first));
    CHECK_FALSE(has(door));
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "a file the world can't take all of changes nothing") {
    open();
    edit(file(lamp), [](Json& held) {
        held["name"] = "Torch";
        held["parent"] = first; // no object has it
    });
    take({file(lamp)});
    CHECK(got(lamp)["name"] == Json("Lamp"));
    CHECK(hub->seq() == 0);
    CHECK(listed() == std::vector<std::string>{spelled(file(lamp))});
}

// Only the hub writes the file here, so a change logged by anybody else is an old read applied over a newer write.
TEST_CASE_FIXTURE(Edited, "the hub's own writes made while it reads a file don't come back as edits") {
    open();
    std::atomic<bool> done = false;
    auto reading = std::async(std::launch::async, [&] {
        while (!done) take({file(lamp)});
    });
    for (int lumens = 1; lumens <= 200; lumens++) call("remy", "object.set", setting(lamp, "light.lumens", std::to_string(lumens)));
    done = true;
    reading.get();
    const auto changes = log();
    CHECK(std::ranges::count_if(changes, [](const Json& change) { return change["maker"] != Json("remy"); }) == 0);
}

TEST_CASE_FIXTURE(Edited, "makers, edits by hand and rescans at once leave the world as the files have it") {
    remember();
    open();
    constexpr int makers = 4, edits = 60;
    const std::vector<std::string> pool = {lamp, door, first, second};
    std::atomic<bool> edited = false;

    std::vector<std::future<void>> running;
    for (int maker = 0; maker < makers; maker++)
        running.push_back(std::async(std::launch::async, [&, maker] {
            std::mt19937 random(maker);
            const auto name = "maker" + std::to_string(maker);
            while (!edited) {
                const auto id = pool[random() % pool.size()];
                const auto light = "{\"id\": \"" + id + "\", \"component\": \"light\"}";
                switch (random() % 5) {
                case 0:
                    call(name, "object.set", setting(id, "light.lumens", std::to_string(1 + random() % 700)));
                    break;
                case 1:
                    call(name, "object.add", light);
                    break;
                case 2:
                    call(name, "object.remove", light);
                    break;
                case 3:
                    call(name, "object.create", "{\"name\": \"Box\", \"scene\": \"Room\", \"id\": \"" + id + "\"}");
                    break;
                case 4:
                    call(name, "object.delete", idOnly(id));
                    break;
                }
            }
        }));
    running.push_back(std::async(std::launch::async, [&] {
        while (!edited) hub->rescan();
    }));

    std::mt19937 random(99);
    for (int each = 0; each < edits; each++) {
        const auto id = pool[random() % pool.size()];
        const auto target = file(id);
        std::error_code busy;
        const auto kind = random() % 6;
        if (kind == 0) {
            files::remove(target, busy);
        } else {
            auto extra = lit(static_cast<double>(1 + random() % 700));
            if (kind == 1) extra["parent"] = lamp;
            // Beside the target and swapped in, as Git and most editors do.
            auto beside = target;
            beside += ".hand.tmp";
            spill(beside, kind == 2 ? std::string("{ not json") : object(id, "Hand" + std::to_string(each), extra));
            (void)orrery::platform::replace(beside, target);
        }
        take({target});
    }
    edited = true;
    for (auto& each : running) each.get();
    hub->rescan();

    // What the hub couldn't take, it keeps the last good version of. Every such file has to be one a fresh load finds fault
    // with too, and is then removed so that the two can be compared.
    const auto project = orrery::Project::open(folder).value();
    for (int round = 0; round < 5; round++) {
        std::vector<std::string> wrong;
        for (const auto& problem : orrery::validate(project, schema, migrations)) wrong.push_back(problem.file);
        bool removed = false;
        for (const auto& problem : hub->problems()) {
            if (problem.detail == "not canonical") continue;
            CAPTURE(problem.file);
            CAPTURE(problem.detail);
            CHECK(std::ranges::count(wrong, problem.file) > 0);
            removed = files::remove(folder / problem.file) || removed;
        }
        if (!removed) break;
        hub->rescan();
    }
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}
