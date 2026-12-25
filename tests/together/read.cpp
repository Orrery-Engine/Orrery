// scene.read under writers and over HTTP: whether a world filled from it keeps step with the hub.
#include "../unit/desk.h"

#include "core/hash.h"
#include "hub/server.h"
#include "link/ask.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int writers = 8;
constexpr int setsEach = 200;
constexpr int reads = 50;
// How far the seq has to be for each read after the last, which spreads them over the writes with
// no clock.
constexpr int readEvery = 32;

// The objects in the prefab the HTTP cases place, its root among them.
constexpr int fieldSize = 10'000;

const std::string token = "these-words-stand-in-for-a-token";
const std::string box = "e_222222222222";

// How long a read is held in the middle before it goes on by itself. Only a hub that kept its lock
// comes to that, and its test fails where it would have hung.
constexpr auto holdLimit = std::chrono::seconds(5);

struct Trap {
    int value = 0;
};

// A desk with a trap on its door, which can stop one read halfway through laying out its answer.
struct Snare : Desk {
    std::atomic<bool> armed = false;
    std::atomic<bool> gaveUp = false;
    std::promise<void> started;
    std::promise<void> let;
    std::future<void> go = let.get_future();

    Snare() {
        auto trapped = orrery::field("value", &Trap::value);
        trapped.read = [this, read = trapped.read](const void* at) {
            if (armed.exchange(false)) {
                started.set_value();
                gaveUp = go.wait_for(holdLimit) != std::future_status::ready;
            }

            return read(at);
        };
        schema.add<Trap>("trap", "", {trapped});

        open();
        const Json added = Json::Map{{"id", door}, {"component", "trap"}};
        REQUIRE(hub->run({"object.add", added, "remy"}).ok());
    }

    // Kit reads the room, and meanwhile runs while the answer is half laid out. Gives the answer.
    Json readAround(const std::function<void()>& meanwhile) {
        armed = true;
        auto reading = std::async(std::launch::async, [this] { return call("kit", "scene.read", R"({"scene": "Room"})"); });
        REQUIRE(started.get_future().wait_for(holdLimit) == std::future_status::ready);

        meanwhile();
        let.set_value();

        auto read = reading.get();
        CHECK_FALSE(gaveUp);
        REQUIRE(read.ok());
        return read.value();
    }

    // A maker sets the lamp's lumens, and gets back what the hub answered.
    Json light(const std::string& maker, const std::string& lumens) {
        auto set = call(maker, "object.set", setting(lamp, "light.lumens", lumens));
        REQUIRE(set.ok());
        return set.value();
    }

    // The hash of a world filled from a read.
    std::string rebuilt(const Json& read) const {
        orrery::World world(schema);
        REQUIRE(orrery::fill(world, read["objects"], migrations).ok());
        return orrery::hex(orrery::hash(world));
    }
};

// A server over a desk's hub, and a project with one instance of a prefab of many objects in it.
struct Field : Desk {
    std::unique_ptr<orrery::Server> server;
    int port = 0;

    // Two files on disk, where making each object would write one. The name is put on every object
    // inside.
    void serve(const std::string& name) {
        const auto root = Id{1}.text();
        Json objects = Json::Map{{root, Json::Map{{"name", "Root"}}}};

        for (int each = 2; each <= fieldSize; each++) {
            const Json position = Json::List{1.0, 2.0, static_cast<double>(each)};
            objects[Id{static_cast<uint64_t>(each)}.text()] =
                Json::Map{{"name", name}, {"parent", root}, {"transform", Json::Map{{"position", position}}}};
        }

        const Json prefab =
            Json::Map{{"id", "p_222222222222"}, {"name", "Field"}, {"objects", std::move(objects)}, {"root", root}, {"v", 1}};
        const Json instance = Json::Map{{"id", box}, {"name", "Field"}, {"prefab", "p_222222222222"}, {"v", 1}};
        spill(folder / "prefabs" / "p_222222222222.json", orrery::write(prefab));
        spill(file(box), orrery::write(instance));

        open();
        REQUIRE(hub->problems().empty());
        server = std::make_unique<orrery::Server>(*hub, token);
        port = server->listen().value();
    }

    orrery::Result<Json> overHttp() const { return orrery::ask(port, token, {"scene.read", Json::Map{{"scene", "Room"}}, "kit"}); }

    ~Field() { server.reset(); }
};

// What one read gave, and the world filled from it.
struct Taken {
    uint64_t seq = 0;
    std::string hash;
    std::unique_ptr<orrery::World> world;
};

} // namespace

TEST_CASE_FIXTURE(Desk, "a read taken while eight makers write catches up to the hub") {
    remember();
    open();

    std::atomic<int> writing = writers;
    std::atomic<int> refused = 0;
    std::vector<std::thread> threads;

    for (int writer = 0; writer < writers; writer++) {
        threads.emplace_back([&, writer] {
            const std::string* objects[] = {&room, &door, &lamp};

            for (int each = 0; each < setsEach; each++) {
                // A name no other set gives, so that a missed set can't be made up for by a later one.
                const auto name = std::to_string(writer) + "-" + std::to_string(each);
                const auto& object = *objects[(writer + each) % 3];
                const Json params = Json::Map{{"id", object}, {"path", "name"}, {"value", name}};
                auto set = hub->run({"object.set", params, "maker" + std::to_string(writer)});

                if (!set.ok()) {
                    refused++;
                }
            }

            writing--;
        });
    }

    std::vector<Taken> taken;
    std::vector<std::string> faults;
    threads.emplace_back([&] {
        for (int each = 0; each < reads; each++) {
            while (hub->seq() < static_cast<uint64_t>(each * readEvery) && writing > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }

            auto read = hub->run({"scene.read", Json::Map{{"scene", "Room"}}, "kit"});
            if (!read.ok()) {
                faults.push_back(read.error().detail);
                continue;
            }

            auto world = std::make_unique<orrery::World>(schema);
            auto filled = orrery::fill(*world, read.value()["objects"], migrations);
            if (!filled.ok()) {
                faults.push_back(filled.error().detail);
                continue;
            }

            const auto seq = static_cast<uint64_t>(read.value()["seq"].asInt());
            taken.push_back({seq, read.value()["hash"].asText(), std::move(world)});
        }
    });

    for (auto& thread : threads) {
        thread.join();
    }

    CHECK(refused == 0);
    CHECK(faults.empty());
    REQUIRE(taken.size() == reads);
    auto early = [](const Taken& read) { return read.seq < writers * setsEach; };
    CHECK(std::ranges::any_of(taken, early));

    // A second world is stepped through the log one command at a time, and each read is compared with
    // it at the read's own seq, before anything has had a chance to put a fault right.
    orrery::Commands commands(schema, migrations, known);
    orrery::Random ids(1);
    const auto log = call("kit", "changes", R"({"since": 0})").value();
    const auto& changes = log["changes"].asList();
    REQUIRE(changes.size() == writers * setsEach);

    auto apply = [&](orrery::World& world, const Json& change) {
        const orrery::Command command{change["method"].asText(), change["params"], change["maker"].asText()};
        return commands.apply(world, command, ids).ok();
    };

    int compared = 0;
    int wrong = 0;
    int failed = 0;

    for (size_t step = 0; step <= changes.size(); step++) {
        if (step && !apply(replay, changes[step - 1])) {
            failed++;
        }

        for (const auto& read : taken) {
            if (read.seq != step) {
                continue;
            }

            compared++;
            const auto there = orrery::hex(orrery::hash(replay));
            if (read.hash != there || orrery::hex(orrery::hash(*read.world)) != there) {
                wrong++;
            }
        }
    }

    CHECK(compared == reads);
    CHECK(wrong == 0);

    // And each filled world, carried on by the changes since its read, ends where the hub did.
    int behind = 0;

    for (auto& read : taken) {
        for (size_t step = read.seq; step < changes.size(); step++) {
            if (!apply(*read.world, changes[step])) {
                failed++;
            }
        }

        if (orrery::hash(*read.world) != hub->hash(scene)) {
            behind++;
        }
    }

    CHECK(failed == 0);
    CHECK(behind == 0);
}

TEST_CASE_FIXTURE(Snare, "a write made during a read lands at once and isn't in the answer") {
    light("remy", "450");
    const auto seq = hub->seq();
    const auto hash = orrery::hex(hub->hash(scene));

    const auto read = readAround([&] { light("remy", "300"); });

    CHECK(read["objects"][lamp]["light"]["lumens"] == Json(450.0));
    CHECK(read["seq"] == Json(seq));
    CHECK(read["hash"] == Json(hash));
    CHECK(rebuilt(read) == hash);
}

TEST_CASE_FIXTURE(Snare, "a reader replacing a value written during its read is told so") {
    light("remy", "450");

    readAround([&] { light("remy", "300"); });
    const auto set = light("kit", "200");

    CHECK(set["replaced"]["by"] == Json("remy"));
    CHECK(set["replaced"]["value"] == Json(300.0));
}

TEST_CASE_FIXTURE(Snare, "an object got during a maker's own read stays seen after it") {
    readAround([&] {
        light("remy", "300");
        REQUIRE(call("kit", "object.get", idOnly(lamp)).ok());
    });

    CHECK_FALSE(light("kit", "200").has("replaced"));
}

TEST_CASE_FIXTURE(Snare, "an object deleted during a read is still in the answer") {
    light("remy", "450");

    const auto read = readAround([&] { REQUIRE(call("remy", "object.delete", idOnly(lamp)).ok()); });

    CHECK(read["objects"].has(lamp));
    CHECK(rebuilt(read) == read["hash"].asText());
    CHECK(call("kit", "object.get", idOnly(lamp)).error().code == "notFound");
    CHECK(call("kit", "scene.read", R"({"scene": "Room"})").value()["objects"].asMap().size() == 2);
}

TEST_CASE_FIXTURE(Snare, "a value replaced during its maker's read is noticed with the answer") {
    light("kit", "450");

    const auto read = readAround([&] { light("remy", "300"); });

    REQUIRE(read["notices"].asList().size() == 1);
    const auto& notice = read["notices"].asList().front();
    CHECK(notice["by"] == Json("remy"));
    CHECK(notice["seq"].asInt() > read["seq"].asInt());
}

TEST_CASE_FIXTURE(Field, "a scene that only its wrapping makes too large is refused as range") {
    // Long names, so that the scene is most of the limit with few enough lines for two files.
    serve(std::string(500, 'a'));

    // The names are padded until the bare result is under the limit by half of what the wrapping's
    // indenting adds.
    auto first = overHttp();
    REQUIRE(first.ok());
    const size_t bare = orrery::write(first.value()).size();
    const size_t indent = orrery::write(Json::Map{{"result", first.value()}}).size() - bare;
    const size_t wanted = orrery::textLimit - indent / 2;
    REQUIRE(wanted > bare);
    const std::string padded = "Field" + std::string(wanted - bare, 'a');
    const Json rename = Json::Map{{"id", box}, {"path", "name"}, {"value", padded}};
    REQUIRE(hub->run({"object.set", rename, "remy"}).ok());

    auto refused = overHttp();
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "range");
    CHECK(refused.error().path == "scene");
}

TEST_CASE_FIXTURE(Field, "ten thousand objects are read over HTTP") {
    serve("Post");

    auto start = orrery::platform::now();
    auto ran = hub->run({"scene.read", Json::Map{{"scene", "Room"}}, "kit"});
    const double held = orrery::platform::now() - start;
    REQUIRE(ran.ok());

    start = orrery::platform::now();
    auto read = overHttp();
    const double took = orrery::platform::now() - start;
    REQUIRE(read.ok());
    // The sample's three beside the instance.
    CHECK(read.value()["objects"].asMap().size() == fieldSize + 3);

    const Json sent = Json::Map{{"jsonrpc", "2.0"}, {"id", 1}, {"result", read.value()}};
    const size_t bytes = orrery::write(sent).size();
    const size_t count = read.value()["objects"].asMap().size();
    // The build job's summary shows a line that starts with "timed:".
    MESSAGE("timed: scene.read of ", count, " objects: ", took * 1000, " ms over HTTP, ", held * 1000, " ms in hub->run, ", bytes,
            " bytes");
}
