#include "desk.h"
#include "linked.h"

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

const std::string first = "e_222222222222", second = "e_333333333333", third = "e_666666666666";
// The crate prefab, and the ID its lid has inside it.
const std::string crateId = "p_222222222222", top = "e_555555555555";

// In seconds, the gap between two writes that spoils a go at rescanning a file while it's written. It's the pause between
// rescan's two looks, and a writer held up that long can have both of them find the same bytes.
constexpr double longestGap = 0.05;
// In seconds, how long that test keeps starting goes until one counts, as a busy machine can spoil many in a row.
constexpr double patience = 30;

// An object's file as the hub would lay it out. extra holds its components, and a parent if it has one.
std::string object(const std::string& id, const std::string& name, Json extra = Json::Map()) {
    extra["id"] = id;
    extra["name"] = name;
    extra["v"] = 1;
    return orrery::write(extra);
}

Json under(const std::string& parent) { return Json::Map{{"parent", parent}}; }

Json lit(double lumens) { return Json::Map{{"light", Json::Map{{"lumens", lumens}}}}; }

// What an instance's file holds beside its name, with the lid's lumens overridden when they're given.
Json instanced(const std::string& prefab = crateId, double lumens = 0) {
    Json extra = Json::Map{{"prefab", prefab}};
    if (lumens) extra["overrides"] = Json::Map{{top, lit(lumens)}};
    return extra;
}

// What somebody with a text editor does: the file's own JSON, changed and saved.
template <class Change> void edit(const files::path& file, const Change& change) {
    auto held = orrery::parse(slurp(file)).value();
    change(held);
    spill(file, orrery::write(held));
}

struct Edited : Desk {
    // Beside the project, for what a test moves out of it to link back to.
    const files::path aside = folder.string() + " aside";

    Edited() { files::remove_all(aside); }
    ~Edited() {
        std::error_code ignored;
        files::remove_all(aside, ignored);
    }

    // Moves a file or a folder of the project out of it, and gives where it went.
    files::path away(const files::path& from) const {
        files::create_directories(aside);
        const auto to = aside / from.filename();
        files::rename(from, to);
        return to;
    }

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
    files::path prefabFile(const std::string& id = crateId) const { return folder / "prefabs" / (id + ".json"); }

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

TEST_CASE_FIXTURE(Edited, "an edit made to a file has a title") {
    open();
    edit(file(lamp), [](Json& held) { held["name"] = "Torch"; });
    take({file(lamp)});
    pulled();
    take({sceneFile(Id::parse("s_222222222222").value())});

    const auto changes = log();
    REQUIRE(changes.size() == 2);
    CHECK(changes[0]["title"] == Json("Rename Lamp"));
    CHECK(changes[1]["title"] == Json("Create scene Yard"));
}

TEST_CASE_FIXTURE(Edited, "a prefab that appeared on disk has a title with its name") {
    open();
    spill(prefabFile(), cratePrefab());
    take({prefabFile()});

    const auto changes = log();
    REQUIRE(changes.size() == 1);
    CHECK(changes[0]["title"] == Json("Make a prefab of Crate"));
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
    // A go only counts when the writer was never held up, which puts a write between the two looks.
    bool counted = false;
    const double deadline = orrery::platform::now() + patience;
    while (!counted && orrery::platform::now() < deadline) {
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
        counted = writing.get() < longestGap;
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

TEST_CASE_FIXTURE(Edited, "an undo goes past a change that was written over from outside") {
    open();
    const auto name = got(door)["name"];
    call("remy", "object.set", setting(door, "name", "\"Hatch\""));
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});
    const auto files = snapshot(folder);
    const auto logged = log().size();

    const auto skipped = call("remy", "undo").value();

    CHECK(skipped["skipped"] == Json("Your change to Lamp was skipped, as an edit made outside the hub since stands in its way. "
                                     "Undo again for the one before it."));
    CHECK(skipped["seq"] == Json(3));
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
    CHECK(log().size() == logged);
    CHECK(snapshot(folder) == files);

    REQUIRE(call("remy", "undo").ok());
    CHECK(got(door)["name"] == name);
}

TEST_CASE_FIXTURE(Edited, "an undo goes past a change to an object that was deleted from outside") {
    open();
    const auto name = got(door)["name"];
    call("remy", "object.set", setting(door, "name", "\"Hatch\""));
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    files::remove(file(lamp));
    take({file(lamp)});

    const auto skipped = call("remy", "undo").value()["skipped"].asText();

    CHECK(skipped.find("Your change to " + lamp + " was skipped") == 0);
    CHECK_FALSE(has(lamp));
    REQUIRE(call("remy", "undo").ok());
    CHECK(got(door)["name"] == name);
}

TEST_CASE("another maker's write wins over an edit from outside, whoever is named first or wrote last") {
    // kit is ahead of outside by name and remy behind it.
    for (const bool kitUndoes : {false, true}) {
        for (const bool outsideLast : {false, true}) {
            CAPTURE(kitUndoes);
            CAPTURE(outsideLast);
            const std::string mine = kitUndoes ? "kit" : "remy", theirs = kitUndoes ? "remy" : "kit";
            Edited desk;
            desk.open();
            desk.call(mine, "object.set", setting(lamp, "light.lumens", "450"));
            const auto byHand = [&] {
                edit(desk.file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
                desk.take({desk.file(lamp)});
            };
            if (!outsideLast) byHand();
            desk.call(theirs, "object.set", setting(lamp, "light.lumens", "400"));
            if (outsideLast) byHand();

            const auto refused = desk.call(mine, "undo");

            REQUIRE_FALSE(refused.ok());
            CHECK(refused.error().code == "conflict");
            CHECK(refused.error().detail.find(theirs) == 0);
            REQUIRE(desk.call(theirs, "undo").ok());
            CHECK(desk.call(mine, "undo").value().has("skipped"));
            CHECK(desk.value(lamp, "light", "lumens") == Json(300.0));
        }
    }
}

TEST_CASE_FIXTURE(Edited, "a redo goes past a change that was written over from outside") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("remy", "undo").ok());
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});

    const auto skipped = call("remy", "redo").value();

    CHECK(skipped["skipped"] == Json("Your change to Lamp was skipped, as an edit made outside the hub since stands in its way. "
                                     "Redo again for the one after it."));
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
    CHECK(call("remy", "redo").error().detail == "There's nothing to redo.");
}

TEST_CASE_FIXTURE(Edited, "a change that was skipped isn't there to undo or redo again") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});

    CHECK(call("remy", "undo").value().has("skipped"));

    CHECK(call("remy", "undo").error().detail == "There's nothing to undo.");
    CHECK(call("remy", "redo").error().detail == "There's nothing to redo.");
}

TEST_CASE_FIXTURE(Edited, "a skipped change still stops another maker's older undo writing over it") {
    open();
    const auto light = "{\"id\": \"" + lamp + "\", \"component\": \"light\"}";
    call("kit", "object.set", setting(lamp, "light.kind", "\"spot\""));
    call("kit", "object.set", setting(lamp, "light.kind", "\"sun\""));
    REQUIRE(call("remy", "object.remove", light).ok());
    REQUIRE(call("remy", "object.add", light).ok());
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});
    CHECK(call("remy", "undo").value().has("skipped"));
    CHECK(call("remy", "undo").value().has("skipped"));

    CHECK(call("kit", "undo").value().has("skipped"));
    CHECK(call("kit", "undo").value().has("skipped"));

    CHECK(value(lamp, "light", "kind") == Json()); // the default, as Remy's light had it
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
}

TEST_CASE_FIXTURE(Edited, "a maker gets past a skipped delete to what was done to the object before") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    REQUIRE(call("remy", "object.delete", idOnly(lamp)).ok());
    files::remove(file(room));
    take({file(room)});

    CHECK(call("remy", "undo").value().has("skipped"));
    const auto before = call("remy", "undo");

    REQUIRE(before.ok());
    CHECK(before.value().has("skipped"));
    CHECK(call("remy", "undo").error().detail == "There's nothing to undo.");
}

TEST_CASE_FIXTURE(Edited, "a skipped change doesn't hide a newer hand edit from another maker's undo") {
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    call("kit", "object.set", setting(door, "name", "\"Hatch\""));
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    edit(file(door), [](Json& held) { held["name"] = "Gate"; });
    take({file(lamp), file(door)});
    CHECK(call("remy", "undo").value().has("skipped"));

    CHECK(call("kit", "undo").value().has("skipped"));

    CHECK(got(door)["name"] == Json("Gate"));
}

TEST_CASE_FIXTURE(Edited, "a skipped move doesn't stop another maker taking back its old parent") {
    open();
    const auto shelf = call("otis", "object.create", R"({"name": "Shelf", "scene": "Room"})").value()["id"].asText();
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "\"" + shelf + "\"")).ok());
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "null")).ok());
    edit(file(lamp), [](Json& held) { held["parent"] = room; });
    take({file(lamp)});
    CHECK(call("remy", "undo").value().has("skipped"));
    CHECK(call("remy", "undo").value().has("skipped"));

    REQUIRE(call("otis", "undo").ok());

    CHECK_FALSE(has(shelf));
}

TEST_CASE_FIXTURE(Edited, "a skip over an object put under it from outside names the maker's own") {
    open();
    const auto shelf = call("remy", "object.create", R"({"name": "Shelf", "scene": "Room"})").value()["id"].asText();
    spill(file(first), object(first, "Book", under(shelf)));
    take({file(first)});

    const auto skipped = call("remy", "undo").value()["skipped"].asText();

    CHECK(skipped.find("Your change to Shelf was skipped") == 0);
    CHECK(has(shelf));
    CHECK(has(first));
}

TEST_CASE_FIXTURE(Edited, "a skip over a parent deleted from outside names the maker's own object") {
    open();
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "null")).ok());
    files::remove(file(room));
    take({file(room)});

    const auto skipped = call("remy", "undo").value()["skipped"].asText();

    CHECK(skipped.find("Your change to Lamp was skipped") == 0);
    CHECK_FALSE(got(lamp).has("parent"));
}

TEST_CASE_FIXTURE(Edited, "an undo goes past a move that an edit from outside has made into a loop") {
    open();
    const auto name = got(door)["name"];
    call("remy", "object.set", setting(door, "name", "\"Hatch\""));
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "null")).ok());
    edit(file(room), [](Json& held) { held["parent"] = lamp; });
    take({file(room)});
    const auto files = snapshot(folder);
    const auto logged = log().size();

    const auto skipped = call("remy", "undo").value();

    CHECK(skipped["skipped"] == Json("Your change to Lamp was skipped, as an edit made outside the hub since stands in its way. "
                                     "Undo again for the one before it."));
    CHECK(skipped["seq"] == Json(3));
    CHECK_FALSE(got(lamp).has("parent"));
    CHECK(log().size() == logged);
    CHECK(snapshot(folder) == files);

    REQUIRE(call("remy", "undo").ok());
    CHECK(got(door)["name"] == name);
}

TEST_CASE_FIXTURE(Edited, "an undo goes past a loop that an edit from outside closed further up") {
    open();
    spill(file(first), object(first, "Hall"));
    edit(file(room), [](Json& held) { held["parent"] = first; });
    take({file(first), file(room)});
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "null")).ok());
    // The room stays under the hall, and the hall is what goes under the lamp.
    edit(file(first), [](Json& held) { held["parent"] = lamp; });
    take({file(first)});

    const auto skipped = call("remy", "undo").value()["skipped"].asText();

    CHECK(skipped.find("Your change to Lamp was skipped") == 0);
    CHECK_FALSE(got(lamp).has("parent"));
}

TEST_CASE_FIXTURE(Edited, "a redo goes past a move that an edit from outside has made into a loop") {
    open();
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "\"" + door + "\"")).ok());
    REQUIRE(call("remy", "undo").ok());
    edit(file(door), [](Json& held) { held["parent"] = lamp; });
    take({file(door)});

    const auto skipped = call("remy", "redo").value();

    CHECK(skipped["skipped"] == Json("Your change to Lamp was skipped, as an edit made outside the hub since stands in its way. "
                                     "Redo again for the one after it."));
    CHECK(got(lamp)["parent"] == Json(room));
}

TEST_CASE_FIXTURE(Edited, "another maker's link in a loop wins over an edit from outside") {
    open();
    spill(file(first), object(first, "Hall"));
    take({file(first)});
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "null")).ok());
    edit(file(first), [](Json& held) { held["parent"] = lamp; });
    edit(file(room), [](Json& held) { held["parent"] = lamp; });
    take({file(first), file(room)});
    // Kit's undo puts the room back under the lamp, so the loop outlasts it.
    REQUIRE(call("kit", "object.set", setting(room, "parent", "\"" + first + "\"")).ok());

    const auto refused = call("remy", "undo");

    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "conflict");
    CHECK(refused.error().detail.find("kit") == 0);
    REQUIRE(call("kit", "undo").ok());
    CHECK(call("remy", "undo").value().has("skipped"));
}

TEST_CASE_FIXTURE(Edited, "an undo goes in when an edit from outside moved its parent out of harm's way") {
    open();
    REQUIRE(call("remy", "object.set", setting(lamp, "parent", "null")).ok());
    spill(file(first), object(first, "Hall"));
    edit(file(room), [](Json& held) { held["parent"] = first; });
    take({file(first), file(room)});

    const auto undone = call("remy", "undo").value();

    CHECK_FALSE(undone.has("skipped"));
    CHECK(got(lamp)["parent"] == Json(room));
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

TEST_CASE_FIXTURE(Edited, "an instance whose prefab is missing is listed and stays out of the world") {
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

TEST_CASE_FIXTURE(Edited, "a file named by the ID of an object inside an instance is refused as taken") {
    const auto lid = crate();
    const auto before = hub->seq();

    auto lidded = lit(300);
    lidded["parent"] = "e_222222222222";
    spill(file(lid), object(lid, "Lid", lidded));
    take({file(lid)});

    CHECK(hub->seq() == before);
    CHECK(value(lid, "light", "lumens") == Json());
    REQUIRE(listed() == std::vector<std::string>{spelled(file(lid))});
    CHECK(hub->problems()[0].code == "taken");

    files::remove(file(lid));
    take({file(lid)});

    CHECK(listed().empty());
    CHECK(has(lid));
}

// Each order is tried on a fresh project, and last of all the four files at once.
TEST_CASE("a new prefab and its instances are taken in whatever order their files come") {
    std::vector<int> order = {0, 1, 2, 3};
    bool more = true;
    for (int tried = 0; tried <= 24; tried++) {
        Edited desk;
        desk.remember();
        desk.open();
        const std::vector<files::path> pulled = {desk.prefabFile(), desk.file(first), desk.file(second), desk.file(third)};
        spill(pulled[0], cratePrefab());
        spill(pulled[1], object(first, "One", instanced()));
        spill(pulled[2], object(second, "Two", instanced(crateId, 300)));
        spill(pulled[3], object(third, "Three", instanced()));

        CAPTURE(tried);
        CAPTURE(order[0] * 1000 + order[1] * 100 + order[2] * 10 + order[3]);
        if (more)
            for (int each : order) desk.take({pulled[each]});
        else
            desk.take(pulled);

        for (const auto& box : {first, second, third}) CHECK(desk.has(Desk::lid(box)));
        CHECK(desk.value(Desk::lid(second), "light", "lumens") == Json(300.0));
        CHECK(desk.listed().empty());
        CHECK(desk.reloaded(desk.scene) == desk.hub->hash(desk.scene));
        CHECK(desk.replayed() == desk.hub->hash(desk.scene));
        more = std::next_permutation(order.begin(), order.end());
    }
}

TEST_CASE_FIXTURE(Edited, "overrides changed, added and taken out by hand are taken in, and the loser is told") {
    spill(prefabFile(), cratePrefab());
    remember();
    const auto lid = crate(first);
    call("remy", "object.set", setting(lid, "light.lumens", "450"));

    spill(file(first), object(first, "Crate", Json::Map{{"parent", room}, {"prefab", crateId}, {"overrides", Json::Map{{top, lit(300)}}}}));
    take({file(first)});
    CHECK(value(lid, "light", "lumens") == Json(300.0));
    const auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["yours"] == Json(450.0));
    CHECK(told[0]["theirs"] == Json(300.0));

    edit(file(first), [](Json& held) {
        held["name"] = "Chest";
        held["overrides"][top]["light"]["kind"] = "spot";
    });
    take({file(first)});
    CHECK(got(first)["name"] == Json("Chest"));
    CHECK(value(lid, "light", "kind") == Json("spot"));

    edit(file(first), [](Json& held) { held.erase("overrides"); });
    take({file(first)});
    CHECK(value(lid, "light", "lumens") == Json());
    CHECK(value(lid, "light", "kind") == Json());
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "an override that says what the prefab says is taken in and listed as layout") {
    spill(prefabFile(), R"({"id": "p_222222222222", "name": "Crate", "objects": {"e_444444444444": {"name": "Crate"},
        "e_555555555555": {"light": {"lumens": 7}, "name": "Lid", "parent": "e_444444444444"}},
        "root": "e_444444444444", "v": 1})");
    open();
    spill(file(first), object(first, "Crate", instanced(crateId, 7)));
    take({file(first)});
    CHECK(has(Desk::lid(first)));
    const auto problems = hub->problems();
    CHECK(std::ranges::count_if(problems, [](const auto& each) { return each.path == "overrides.e_555555555555.light.lumens"; }) == 1);
}

TEST_CASE_FIXTURE(Edited, "a pulled prefab is logged once, with no scene, ahead of its instances") {
    open();
    spill(prefabFile(), cratePrefab());
    spill(file(first), object(first, "One", instanced()));
    spill(file(second), object(second, "Two", instanced()));
    take({file(first), prefabFile(), file(second)});
    const auto seq = hub->seq();

    take({prefabFile()});
    hub->rescan();

    CHECK(hub->seq() == seq);
    auto changes = log();
    REQUIRE(changes.size() == 3);
    CHECK(changes[0]["method"] == Json("prefab.create"));
    CHECK(changes[0]["maker"] == Json("outside"));
    CHECK(changes[0]["params"] == Json(Json::Map{{"id", crateId}, {"name", "Crate"}}));
    CHECK(changes[0]["scene"] == Json());
    CHECK(changes[1]["method"] == Json("object.create"));
    CHECK(changes[2]["method"] == Json("object.create"));
}

TEST_CASE_FIXTURE(Edited, "a maker who has done nothing has nothing to undo after a pull") {
    open();
    spill(prefabFile(), cratePrefab());
    spill(file(first), object(first, "Crate", instanced()));
    take({prefabFile(), file(first)});

    auto refused = call("remy", "undo");

    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().detail == "There's nothing to undo.");
    CHECK(has(Desk::lid(first)));
}

TEST_CASE_FIXTURE(Edited, "an undo after a pull takes back the maker's rename and keeps what was pulled") {
    open();
    const auto name = got(door)["name"];
    REQUIRE(call("remy", "object.set", setting(door, "name", "\"Hatch\"")).ok());
    spill(prefabFile(), cratePrefab());
    spill(file(first), object(first, "Crate", instanced()));
    take({prefabFile(), file(first)});

    REQUIRE(call("remy", "undo").ok());

    CHECK(got(door)["name"] == name);
    CHECK(has(first));
    CHECK(has(Desk::lid(first)));
    CHECK(slurp(prefabFile()) == cratePrefab());
    CHECK(call("remy", "undo").error().detail == "There's nothing to undo.");
}

TEST_CASE_FIXTURE(Edited, "undoing an instance placed from a pulled prefab leaves the prefab") {
    open();
    spill(prefabFile(), cratePrefab());
    take({prefabFile()});
    const auto placing = "{\"name\": \"Crate\", \"id\": \"" + first + "\", \"scene\": \"Room\", \"prefab\": \"" + crateId + "\"}";
    REQUIRE(call("remy", "object.create", placing).ok());

    REQUIRE(call("remy", "undo").ok());

    CHECK_FALSE(has(first));
    CHECK(slurp(prefabFile()) == cratePrefab());
    CHECK(call("remy", "undo").error().detail == "There's nothing to undo.");
    CHECK(call("remy", "object.create", placing).ok());
}

TEST_CASE_FIXTURE(Edited, "a lamp that becomes an instance can't be half undone") {
    spill(prefabFile(), cratePrefab());
    remember();
    open();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));

    spill(file(lamp), object(lamp, "Lamp", Json::Map{{"parent", room}, {"prefab", crateId}}));
    take({file(lamp)});
    const auto told = call("remy", "notices").value()["notices"].asList();
    REQUIRE(told.size() == 1);
    CHECK(told[0]["yours"] == Json(450.0));
    CHECK(told[0]["gone"] == Json(true));
    CHECK(told[0]["by"] == Json("outside"));

    const auto files = snapshot(folder);
    const auto before = hub->hash(scene);
    CHECK(call("remy", "undo").value().has("skipped"));
    CHECK(snapshot(folder) == files);
    CHECK(hub->hash(scene) == before);
    CHECK(got(lamp)["prefab"] == Json(crateId));
    CHECK(has(Desk::lid(lamp)));
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "objects under one that's made again come back under the new one") {
    spill(prefabFile(), cratePrefab());
    remember();
    open();
    spill(file(second), object(second, "Toy", Json::Map{{"parent", lamp}, {"light", Json::Map()}}));
    take({file(second)});
    call("remy", "object.set", setting(second, "light.lumens", "450"));
    const auto plain = slurp(file(lamp));

    spill(file(lamp), object(lamp, "Lamp", Json::Map{{"parent", room}, {"prefab", crateId}}));
    take({file(lamp)});
    CHECK(got(second)["parent"] == Json(lamp));
    CHECK(value(second, "light", "lumens") == Json(450.0));
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));

    // And back to plain.
    spill(file(lamp), plain);
    take({file(lamp)});
    CHECK_FALSE(got(lamp).has("prefab"));
    CHECK_FALSE(has(Desk::lid(lamp)));
    CHECK(got(second)["parent"] == Json(lamp));
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "an instance that changes prefab is made again from the other one") {
    spill(prefabFile(), cratePrefab());
    auto other = orrery::parse(cratePrefab()).value();
    other["id"] = "p_333333333333";
    other["objects"][top]["name"] = "Hatch";
    spill(prefabFile("p_333333333333"), orrery::write(other));
    remember();
    const auto lid = crate(first);

    spill(file(first), object(first, "Crate", Json::Map{{"parent", room}, {"prefab", "p_333333333333"}}));
    take({file(first)});
    CHECK(got(lid)["name"] == Json("Hatch"));
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "an instance that would give an object an ID a file has is listed and stays out") {
    spill(prefabFile(), cratePrefab());
    open();
    spill(file(Desk::lid(first)), "{ not json");
    take({file(Desk::lid(first))});
    spill(file(first), object(first, "Crate", instanced()));
    take({file(first)});

    CHECK_FALSE(has(first));
    const auto problems = hub->problems();
    CHECK(std::ranges::count_if(problems, [](const auto& each) { return each.code == "taken"; }) == 1);

    files::remove(file(Desk::lid(first)));
    take({file(Desk::lid(first))});
    CHECK(has(Desk::lid(first)));
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "writes to an instance are stale while its prefab's file differs, until it's put back") {
    const auto box = first, lid = crate(box);
    call("remy", "object.set", setting(lid, "light.lumens", "450"));
    const auto whole = slurp(prefabFile());
    auto changed = orrery::parse(whole).value();
    changed["objects"][top]["light"]["lumens"] = 7.0;

    spill(prefabFile(), orrery::write(changed));
    take({prefabFile()});
    REQUIRE(listed() == std::vector<std::string>{spelled(prefabFile())});
    CHECK(hub->problems()[0].code == "stale");
    const auto detail = hub->problems()[0].detail;
    CHECK(detail.find("prefabs/p_222222222222.json") != std::string::npos);

    const auto before = snapshot(folder);
    const auto fresh = "{\"name\": \"More\", \"scene\": \"Room\", \"prefab\": \"" + crateId + "\"}";
    const std::vector<std::pair<std::string, std::string>> writes = {
        {"object.set", setting(box, "name", "\"Chest\"")},
        {"object.set", setting(lid, "light.lumens", "7")},
        {"object.delete", idOnly(box)},
        {"object.delete", idOnly(room)},
        {"object.create", fresh},
        {"undo", "{}"},
    };
    for (const auto& [method, params] : writes) {
        CAPTURE(method);
        CAPTURE(params);
        const auto refused = call("remy", method, params);
        REQUIRE_FALSE(refused.ok());
        CHECK(refused.error().code == "stale");
        CHECK(refused.error().detail == detail);
    }
    CHECK(snapshot(folder) == before);
    CHECK(value(lid, "light", "lumens") == Json(450.0));
    CHECK(call("remy", "object.set", setting(door, "name", "\"Hatch\"")).ok());

    spill(prefabFile(), whole);
    take({prefabFile()});
    CHECK(listed().empty());
    CHECK(call("remy", "object.set", setting(lid, "light.lumens", "7")).ok());
}

TEST_CASE_FIXTURE(Edited, "an instance's file changed or deleted while its prefab is stale waits") {
    const auto box = first, lid = crate(box);
    const auto whole = slurp(prefabFile());
    const auto placed = slurp(file(box));
    spill(prefabFile(), whole + "{");
    take({prefabFile()});
    const auto before = hub->hash(scene);

    spill(file(box), object(box, "Chest", Json::Map{{"parent", room}, {"prefab", crateId}}));
    take({file(box)});
    CHECK(hub->hash(scene) == before);
    CHECK(listed().size() == 2);
    for (const auto& problem : hub->problems()) CHECK(problem.code == "stale");

    files::remove(file(box));
    take({file(box)});
    CHECK(hub->hash(scene) == before);
    CHECK(listed().size() == 2);

    spill(file(box), placed);
    spill(prefabFile(), whole);
    take({prefabFile()});
    CHECK(listed().empty());
    CHECK(has(lid));
    CHECK(reloaded(scene) == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "a stale instance leaves with its deleted parent and returns when both are back") {
    spill(prefabFile(), cratePrefab());
    open();
    const auto box = first, lid = Desk::lid(box);
    const auto placing = "{\"name\": \"Crate\", \"id\": \"" + box + "\", \"prefab\": \"" + crateId + "\", \"parent\": \"" + lamp + "\"}";
    REQUIRE(call("kit", "object.create", placing).ok());
    call("remy", "object.set", setting(lid, "light.lumens", "450"));

    const auto whole = slurp(prefabFile()), parent = slurp(file(lamp)), placed = slurp(file(box));
    spill(prefabFile(), whole + "{");
    take({prefabFile()});

    files::remove(file(lamp));
    take({file(lamp)});

    CHECK_FALSE(has(lamp));
    CHECK_FALSE(has(box));
    CHECK_FALSE(has(lid));
    CHECK(slurp(file(box)) == placed);
    const auto problems = hub->problems();
    auto waiting = [&](const auto& each) { return each.file == spelled(file(box)) && each.code == "stale"; };
    CHECK(std::ranges::count_if(problems, waiting) == 1);

    spill(prefabFile(), whole);
    spill(file(lamp), parent);
    take({prefabFile(), file(lamp)});

    CHECK(has(box));
    CHECK(value(lid, "light", "lumens") == Json(450.0));
    CHECK(listed().empty());
    CHECK(reloaded(scene) == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "a prefab's file that's deleted is stale until it's back") {
    spill(prefabFile(), cratePrefab());
    open();
    files::remove(prefabFile());
    hub->rescan();
    REQUIRE(listed() == std::vector<std::string>{spelled(prefabFile())});
    CHECK(hub->problems()[0].code == "stale");

    spill(prefabFile(), cratePrefab());
    hub->rescan();
    CHECK(listed().empty());
}

TEST_CASE_FIXTURE(Edited, "a prefab made through the hub isn't stale when the hub looks at its file") {
    open();
    const auto made = call("remy", "prefab.create", "{\"from\": \"" + lamp + "\"}").value();
    take({prefabFile(made["prefab"].asText()), file(lamp)});
    hub->rescan();
    CHECK(listed().empty());
    CHECK(call("remy", "object.set", setting(lamp, "name", "\"Torch\"")).ok());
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
    spill(prefabFile(), cratePrefab());
    remember();
    const auto box = third, lid = crate(box);
    constexpr int makers = 4, edits = 60;
    const std::vector<std::string> pool = {lamp, door, first, second, box};
    std::atomic<bool> edited = false;

    std::vector<std::future<void>> running;
    for (int maker = 0; maker < makers; maker++)
        running.push_back(std::async(std::launch::async, [&, maker] {
            std::mt19937 random(maker);
            const auto name = "maker" + std::to_string(maker);
            while (!edited) {
                const auto id = pool[random() % pool.size()];
                const auto light = "{\"id\": \"" + id + "\", \"component\": \"light\"}";
                switch (random() % 9) {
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
                case 5:
                    call(name, "object.set", setting(lid, "light.lumens", std::to_string(1 + random() % 700)));
                    break;
                case 6:
                    call(name, "object.create",
                         "{\"name\": \"Box\", \"scene\": \"Room\", \"id\": \"" + box + "\", \"prefab\": \"p_222222222222\"}");
                    break;
                case 7:
                    call(name, "undo");
                    break;
                case 8:
                    call(name, "redo");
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
            const auto lumens = static_cast<double>(1 + random() % 700);
            // The box is mostly an instance, with its lid overridden or not, and now and then a plain object.
            auto extra = id == box && kind != 3 ? instanced(crateId, kind == 4 ? 0 : lumens) : lit(lumens);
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
    // Before the undoing too, which writes files again and could cover a difference.
    CHECK(reloaded(scene) == hub->hash(scene));

    // Nobody may be stuck, so every maker undoes until there's nothing left.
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
    CHECK(reloaded(scene) == hub->hash(scene));
    CHECK(replayed() == hub->hash(scene));
}

TEST_CASE_FIXTURE(Edited, "an objects folder swapped for a junction leaves the world as it was") {
    open();
    const auto objects = file(lamp).parent_path();
    const auto held = away(objects);
    const auto outsideFile = held / file(lamp).filename();
    edit(outsideFile, [](Json& object) { object["light"]["lumens"] = 450.0; });
    const auto bytes = slurp(outsideFile);
    const auto before = value(lamp, "light", "lumens");
    {
        Linked junction(L"/J", objects, held);
        take({file(lamp)});

        CHECK(value(lamp, "light", "lumens") == before);
        CHECK(listed() == std::vector<std::string>{spelled(file(lamp))});
        REQUIRE(!hub->problems().empty());
        CHECK(hub->problems()[0].detail.find("is a link") != std::string::npos);

        const auto refused = call("kit", "object.set", setting(lamp, "light.lumens", "500"));
        REQUIRE_FALSE(refused.ok());
        CHECK(refused.error().code == "invalid");
        CHECK(slurp(outsideFile) == bytes);
    }

    files::rename(held, objects);
    hub->rescan();
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
    CHECK(listed().empty());
}


TEST_CASE_FIXTURE(Edited, "a junction there when the hub opened is off the list once the folder is back") {
    const auto objects = file(lamp).parent_path();
    const auto held = away(objects);
    {
        Linked junction(L"/J", objects, held);
        open();
        CHECK_FALSE(has(lamp));
        CHECK(listed() == std::vector<std::string>{spelled(objects)});
    }

    files::rename(held, objects);
    hub->rescan();
    CHECK(has(lamp));
    CHECK(listed().empty());
}


TEST_CASE_FIXTURE(Edited, "a pulled scene folder that's a junction makes no scene and is listed once") {
    open();
    const Id yard = pulled();
    const auto in = sceneFile(yard).parent_path();
    const auto held = away(in);
    {
        Linked junction(L"/J", in, held);
        take({sceneFile(yard)});
        take({sceneFile(yard)});
        CHECK(listed() == std::vector<std::string>{spelled(in)});
        hub->rescan();
        CHECK(listed() == std::vector<std::string>{spelled(in)});
        CHECK(call("kit", "scene.list").value()["scenes"].asList().size() == 1);
    }

    files::rename(held, in);
    hub->rescan();
    CHECK(call("kit", "scene.list").value()["scenes"].asList().size() == 2);
    CHECK(listed().empty());
}


TEST_CASE_FIXTURE(Edited, "a scene's folder swapped for a junction keeps its objects") {
    open();
    const auto in = sceneFile(scene).parent_path();
    const auto held = away(in);
    {
        Linked junction(L"/J", in, held);
        hub->rescan();
        CHECK(has(lamp));
        CHECK(std::ranges::count(listed(), spelled(in)) == 1);
        CHECK(std::ranges::count(listed(), spelled(file(lamp))) == 1);
        CHECK_FALSE(call("kit", "object.set", setting(lamp, "light.lumens", "500")).ok());
    }

    files::rename(held, in);
    hub->rescan();
    CHECK(has(lamp));
    CHECK(listed().empty());
}


TEST_CASE_FIXTURE(Edited, "a new file that's a link never makes an object") {
    if (!fileLinks(aside)) {
        return;
    }
    open();
    const std::string added = "e_999999999999";
    spill(aside / "added.json", object(added, "Box"));
    Linked link(L"", file(added), aside / "added.json");

    hub->rescan();
    CHECK_FALSE(has(added));
    CHECK(listed() == std::vector<std::string>{spelled(file(added))});

    take({file(added)});
    CHECK_FALSE(has(added));
}


TEST_CASE_FIXTURE(Edited, "nothing is deleted while the scene's scene.json is a link") {
    if (!fileLinks(aside)) {
        return;
    }
    open();
    const auto held = away(sceneFile(scene));
    {
        Linked link(L"", sceneFile(scene), held);
        files::remove(file(lamp));
        take({file(lamp)});
        CHECK(has(lamp));
        CHECK(listed() == std::vector<std::string>{spelled(sceneFile(scene))});
    }

    files::rename(held, sceneFile(scene));
    take({sceneFile(scene)});
    CHECK_FALSE(has(lamp));
    CHECK(listed().empty());
}


TEST_CASE_FIXTURE(Edited, "a model's small file that's mended by hand comes off the list") {
    const auto small = folder / "models" / "box.glb.json";
    spill(folder / "models" / "box.glb", "model");
    spill(small, orrery::write(Json::Map{{"v", 1}}));
    open();
    CHECK(listed() == std::vector<std::string>{spelled(small)});

    spill(small, orrery::write(Json::Map{{"id", "a_2b8d1x0c9k3m"}, {"v", 1}}));
    take({small});
    CHECK(listed().empty());

    spill(small, "{ not json");
    take({small});
    CHECK(listed() == std::vector<std::string>{spelled(small)});
}

TEST_CASE_FIXTURE(Edited, "a skipped change ends the drag under it") {
    open();
    auto stepped = [&](const std::string& step, const std::string& params) {
        REQUIRE(call("remy", "object.set", "{\"step\": \"" + step + "\", " + params.substr(1)).ok());
    };
    stepped("drag", setting(door, "name", "\"Gate\""));
    stepped("other", setting(lamp, "light.lumens", "100"));
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});
    CHECK(call("remy", "undo").value().has("skipped"));

    stepped("drag", setting(door, "name", "\"Hatch\""));
    REQUIRE(call("remy", "undo").ok());

    CHECK(got(door)["name"] == Json("Gate"));
}

TEST_CASE_FIXTURE(Edited, "a step an edit from outside lands in the middle of starts a new entry") {
    open();
    auto drag = [&](int lumens) {
        const auto set = setting(lamp, "light.lumens", std::to_string(lumens));
        REQUIRE(call("remy", "object.set", "{\"step\": \"drag\", " + set.substr(1)).ok());
    };
    drag(100);
    edit(file(lamp), [](Json& held) { held["light"]["lumens"] = 300.0; });
    take({file(lamp)});
    drag(500);

    REQUIRE(call("remy", "undo").ok());
    CHECK(value(lamp, "light", "lumens") == Json(300.0));

    CHECK(call("remy", "undo").value().has("skipped"));
    CHECK(value(lamp, "light", "lumens") == Json(300.0));
}
