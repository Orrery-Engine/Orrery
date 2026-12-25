// A hub and a watch over a real folder, with the files changed the way somebody outside changes them.
#include "../unit/desk.h"
#include "../unit/linked.h"

#include "hub/watch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <semaphore>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

namespace {

// The hub has settled once seq has been still this long, and no test waits for that longer than patience.
constexpr auto calm = 200ms;
constexpr auto patience = 5s;

// Files changed in the checkout test, the calls made to the hub meanwhile and the pause between two of them, which spreads
// them over the time the files take to arrive.
constexpr int checkedOut = 500;
constexpr int asks = 50;
constexpr auto between = 20ms;
// Which of those files, counted from 0, is written broken.
constexpr int spoiled = 7;

struct Watched : Desk {
    std::unique_ptr<orrery::Watch> watch;

    // open rescans before it returns, so whatever changes after this is found by watching and by nothing else.
    void start() {
        open();
        watch = std::move(orrery::Watch::open(*hub, folder).value());
    }

    void settle() {
        const auto deadline = std::chrono::steady_clock::now() + patience;
        auto last = hub->seq();
        auto since = std::chrono::steady_clock::now();

        while (std::chrono::steady_clock::now() < deadline && std::chrono::steady_clock::now() - since < calm) {
            std::this_thread::sleep_for(10ms);
            if (const auto seq = hub->seq(); seq != last) {
                last = seq;
                since = std::chrono::steady_clock::now();
            }
        }
    }

    // For the tests of our own, which wait for the thing they check. settle can return while a loaded hub is still reading.
    template <class Done> bool until(const Done& done) {
        const auto deadline = std::chrono::steady_clock::now() + patience;
        while (!done() && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(10ms);
        return done();
    }

    // The object's file with one value in it changed.
    std::string changed(const std::string& object, const std::string& component, const std::string& field, Json value) const {
        auto held = orrery::parse(slurp(file(object))).value();
        if (component.empty())
            held[field] = std::move(value);
        else
            held[component][field] = std::move(value);
        return orrery::write(held);
    }

    std::string withLumens(double lumens) const { return changed(lamp, "light", "lumens", lumens); }
    std::string withName(const std::string& object, const std::string& name) const { return changed(object, "", "name", name); }

    std::string name(const std::string& object) { return call("kit", "object.get", idOnly(object)).value()["name"].asText(); }
};

} // namespace

TEST_CASE_FIXTURE(Watched, "a file edited by hand shows in the hub as a change from outside") {
    start();
    spill(file(lamp), withLumens(450));
    CHECK(until([&] { return value(lamp, "light", "lumens") == Json(450.0); }));
    auto changes = call("kit", "changes", R"({"since": 0})").value()["changes"].asList();
    REQUIRE_FALSE(changes.empty());
    CHECK(changes.back()["maker"] == Json("outside"));
}

TEST_CASE_FIXTURE(Watched, "the hub's own writes don't come back as changes from outside") {
    start();
    call("remy", "object.set", setting(lamp, "light.lumens", "450"));
    settle();
    CHECK(hub->seq() == 1);
}

TEST_CASE_FIXTURE(Watched, "a broken file is reported and the object keeps its last valid state") {
    start();
    const auto whole = withLumens(450);
    spill(file(lamp), "{ not json");
    CHECK(until([&] { return hub->problems().size() == 1; }));
    CHECK(value(lamp, "light", "lumens") == Json());

    spill(file(lamp), whole);
    CHECK(until([&] { return hub->problems().empty() && value(lamp, "light", "lumens") == Json(450.0); }));
}

TEST_CASE_FIXTURE(Watched, "a file deleted outside removes the object") {
    start();
    files::remove(file(door));
    CHECK(until([&] { return !call("kit", "object.get", idOnly(door)).ok(); }));
    CHECK(call("kit", "object.get", idOnly(door)).error().code == "notFound");
}

TEST_CASE_FIXTURE(Watched, "five hundred files changed at once all arrive and the hub keeps answering") {
    start();
    std::vector<std::string> ids;
    for (int each = 0; each < checkedOut; each++)
        ids.push_back(call("remy", "object.create", R"({"name": "Box", "scene": "Room"})").value()["id"].asText());
    settle();

    std::vector<std::string> renamed;
    for (const auto& id : ids) renamed.push_back(withName(id, "Crate"));

    std::atomic<bool> spilled = false;
    auto asking = std::async(std::launch::async, [&] {
        double longest = 0;
        for (int each = 0; each < asks || !spilled; each++) {
            const double start = orrery::platform::now();
            if (!call("kit", "status").ok()) return -1.0;
            longest = std::max(longest, orrery::platform::now() - start);
            std::this_thread::sleep_for(between);
        }
        return longest;
    });
    for (int each = 0; each < checkedOut; each++) spill(file(ids[each]), each == spoiled ? "{ not json" : renamed[each]);
    spilled = true;
    const double longest = asking.get();

    // The broken one is never written whole, so it keeps its old name and every other takes the new one.
    auto arrived = [&] { return std::ranges::count_if(ids, [&](const std::string& id) { return name(id) == "Crate"; }); };
    CHECK(until([&] { return arrived() == checkedOut - 1 && hub->problems().size() == 1; }));

    MESSAGE("the longest answer took " << longest * 1000 << " ms");
    CHECK(longest >= 0);
    CHECK(arrived() == checkedOut - 1);
    CHECK(hub->problems().size() == 1);
}

TEST_CASE_FIXTURE(Watched, "a pull's instances written ahead of their new prefab are all taken in") {
    start();
    const std::vector<std::string> boxes = {"e_222222222222", "e_333333333333", "e_666666666666"};
    for (const auto& box : boxes) {
        const Json held = Json::Map{{"id", box}, {"name", "Box"}, {"prefab", "p_222222222222"}, {"v", 1}};
        spill(file(box), orrery::write(held));
    }
    CHECK(until([&] { return hub->problems().size() == boxes.size(); }));

    spill(folder / "prefabs" / "p_222222222222.json", cratePrefab());
    auto in = [&](const std::string& box) { return call("kit", "object.get", idOnly(lid(box))).ok(); };
    CHECK(until([&] { return std::ranges::all_of(boxes, in) && hub->problems().empty(); }));

    // A folder that's renamed is told of by its own path alone.
    // Windows refuses while the hub or a scanner still has a file in there open.
    auto moved = [&] {
        std::error_code busy;
        files::rename(folder / "prefabs", folder / "aside", busy);
        return !busy || files::exists(folder / "aside");
    };
    CHECK(until(moved));
    CHECK(until([&] { return hub->problems().size() == 1 && hub->problems()[0].code == "stale"; }));
}

TEST_CASE_FIXTURE(Watched, "a rescan finds a change the watcher never reported") {
    open();
    spill(file(lamp), withLumens(450));
    hub->rescan();
    CHECK(value(lamp, "light", "lumens") == Json(450.0));
}

// The hub is held up inside a call from the watch, by a migration that waits. What changes then, the same file included,
// has to be taken in afterwards. Nothing rescans in the meantime, so only what the watch kept can bring it.
TEST_CASE_FIXTURE(Watched, "a change made while the hub is taking in the one before it is kept") {
    std::atomic<bool> armed = false;
    std::binary_semaphore inside{0}, released{0};
    migrations.add("object", 1, [&](Json&) {
        if (!armed.exchange(false)) return;
        inside.release();
        released.acquire();
    });
    start();
    const auto first = withName(lamp, "First"), second = withName(lamp, "Second"), other = withName(door, "Hatch");
    // The files as the sample has them are a version behind now, and so is each of these.
    armed = true;
    spill(file(lamp), first);
    const bool held = inside.try_acquire_for(patience);
    spill(file(lamp), second);
    spill(file(door), other);
    // Long enough for the watcher to have told of both.
    std::this_thread::sleep_for(calm);
    released.release();
    REQUIRE(held);
    CHECK(until([&] { return name(lamp) == "Second" && name(door) == "Hatch"; }));
}

TEST_CASE_FIXTURE(Watched, "a whole objects folder renamed away and back takes its objects with it") {
    start();
    const auto objects = file(lamp).parent_path();
    const auto aside = objects.parent_path() / "aside";
    files::rename(objects, aside);
    CHECK(until([&] { return !call("kit", "object.get", idOnly(lamp)).ok(); }));
    files::rename(aside, objects);
    CHECK(until([&] { return call("kit", "object.get", idOnly(lamp)).ok(); }));
    CHECK(name(lamp) == "Lamp");
}

TEST_CASE_FIXTURE(Watched, "a file that never goes still doesn't hold up another") {
    start();
    const auto edited = withName(lamp, "Torch");
    std::atomic<bool> done = false;
    auto writing = std::async(std::launch::async, [&] {
        std::ofstream out(file(door), std::ios::binary | std::ios::app);
        while (!done) {
            out << ' ' << std::flush;
            std::this_thread::sleep_for(5ms);
        }
    });
    spill(file(lamp), edited);
    CHECK(until([&] { return name(lamp) == "Torch"; }));
    done = true;
    writing.get();
}

TEST_CASE_FIXTURE(Watched, "a file held so that nobody can read it waits until it's let go") {
    start();
    const auto edited = withName(lamp, "Torch");
    {
        FILE* held = _wfsopen(file(lamp).c_str(), L"wb", _SH_DENYRW);
        REQUIRE(held);
        fputs(edited.c_str(), held);
        fflush(held);
        std::this_thread::sleep_for(calm * 2);
        CHECK(hub->problems().empty());
        fclose(held);
    }
    CHECK(until([&] { return name(lamp) == "Torch"; }));
}

TEST_CASE_FIXTURE(Watched, "a watch closed while files are being written ends") {
    open();
    std::atomic<bool> done = false;
    auto writing = std::async(std::launch::async, [&] {
        for (int each = 0; !done; each++) spill(folder / "scenes" / "noise" / (std::to_string(each % 20) + ".json"), "{}");
    });
    for (int each = 0; each < 20; each++) {
        auto closing = orrery::Watch::open(*hub, folder);
        REQUIRE(closing.ok());
        std::this_thread::sleep_for(std::chrono::milliseconds(each * 5));
    }
    done = true;
    writing.get();
}

TEST_CASE_FIXTURE(Watched, "a junction put where a scene's objects go is listed, and the real folder is taken in") {
    start();
    const auto objects = file(lamp).parent_path();
    const files::path aside = folder.string() + " aside";
    files::remove_all(aside);
    files::create_directories(aside);
    const auto held = aside / "objects", ready = aside / "junction";
    const auto whole = withLumens(450);
    {
        // Made to one side and moved in, so that the folder isn't missing long enough to look deleted.
        Linked junction(L"/J", ready, held);
        files::rename(objects, held);
        files::rename(ready, objects);
        junction.link = objects;
        spill(held / file(lamp).filename(), whole);

        CHECK(until([&] { return !hub->problems().empty(); }));
        settle();
        CHECK(value(lamp, "light", "lumens") == Json());
        CHECK(call("kit", "object.get", idOnly(door)).ok());

        files::rename(objects, ready);
        files::rename(held, objects);
        junction.link = ready;
    }

    CHECK(until([&] { return hub->problems().empty() && value(lamp, "light", "lumens") == Json(450.0); }));
    files::remove_all(aside);
}


TEST_CASE_FIXTURE(Watched, "a link to a file that nobody else can open is still listed") {
    const files::path aside = folder.string() + " aside";
    files::remove_all(aside);
    if (!fileLinks(aside)) {
        return;
    }
    start();
    spill(aside / "held.json", "{}");
    {
        auto* kept = _wfsopen((aside / "held.json").c_str(), L"rb", _SH_DENYRW);
        REQUIRE(kept);
        Linked link(L"", file("e_999999999999"), aside / "held.json");
        CHECK(until([&] { return !hub->problems().empty(); }));
        fclose(kept);
    }
    files::remove_all(aside);
}
