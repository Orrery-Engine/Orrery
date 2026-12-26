#include "sim/sim.h"
#include "command/command.h"
#include "core/hash.h"
#include "describe/builtin.h"
#include "sim/replay.h"
#include "sim/sample.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using orrery::Command;
using orrery::Id;
using orrery::Json;
using orrery::Replay;

namespace {

// In bytes, a name of 5 MiB, which a hub can send. A replay file holds one such name and not two.
constexpr size_t longName = 5 * 1024 * 1024;

// A world with the sample systems over it. Each run needs its own, as sample registers its components once.
struct Game {
    orrery::Schema schema;
    orrery::Migrations migrations;
    orrery::Prefabs prefabs;
    orrery::Commands commands{schema, migrations, prefabs};
    orrery::World world{schema};
    orrery::Sim sim;

    explicit Game(uint64_t seed = 1) : sim(world, commands, prefabs, seed) {
        orrery::builtin(schema);
        orrery::sample(schema, sim);
    }
};

// The same IDs in every game.
std::vector<Id> ids(int count) {
    orrery::Random random(7);
    std::vector<Id> made;
    for (int each = 0; each < count; each++) made.push_back(Id::make(Id::Kind::object, random));
    return made;
}

void wanderer(orrery::World& world, Id id) {
    REQUIRE(world.create(id, "Wanderer").ok());
    REQUIRE(world.add(id, "transform").ok());
    REQUIRE(world.add(id, "velocity").ok());
    REQUIRE(world.add(id, "wander").ok());
}

void crowd(Game& game) {
    for (auto id : ids(20)) wanderer(game.world, id);
}

Command set(Id id, const char* path, Json value) {
    return {"object.set", Json::Map{{"id", id.text()}, {"path", path}, {"value", std::move(value)}}, "remy"};
}

// 600 ticks of 20 wanderers as somebody would play them, noting down what was pressed and edited.
Replay record(uint64_t seed, bool edited = true) {
    Game game(seed);
    crowd(game);
    orrery::Random random(9);
    Replay replay{Id::make(Id::Kind::scene, random), seed, 60, 600, {}, ""};
    replay.start = orrery::hex(orrery::hash(game.world));

    while (game.sim.tick() < replay.ticks) {
        auto tick = game.sim.tick();
        if (tick == 100 || tick == 200) {
            double value = tick == 100 ? 1.0 : 0.0;
            game.sim.press("moveX", value);
            replay.frames[tick].press["moveX"] = value;
        }
        if (tick == 100 && edited) {
            auto faster = set(ids(1)[0], "wander.speed", 3);
            game.sim.edit(faster);
            replay.frames[tick].edits.push_back(faster);
        }
        game.sim.step();
    }

    replay.hash = orrery::hex(game.sim.hash());
    return replay;
}

long long said(const orrery::Sim& sim, const char* name) { return std::ranges::count(sim.events(), name, &orrery::Event::name); }

} // namespace

TEST_CASE("an object with a velocity moves by one sixtieth of it each tick") {
    Game game;
    auto id = ids(1)[0];
    wanderer(game.world, id);
    game.world.set(id, "velocity", "linear", Json::List{6.0, 0.0, 0.0});
    game.sim.step();
    CHECK(game.world.edit<orrery::Transform>(id)->position[0] == doctest::Approx(0.1));
    CHECK(game.sim.tick() == 1);
    CHECK(game.sim.seconds() == 1.0 / 60);
}

TEST_CASE("the same seed and presses give the same hash, and another seed gives a different one") {
    CHECK(record(1).hash == record(1).hash);
    CHECK(record(1).hash != record(2).hash);
}

TEST_CASE("the order objects were made in does not change the result") {
    Game first, second;
    auto made = ids(20);
    for (auto id : made) wanderer(first.world, id);
    std::ranges::reverse(made);
    for (auto id : made) wanderer(second.world, id);

    for (int each = 0; each < 600; each++) {
        first.sim.step();
        second.sim.step();
    }
    CHECK(first.sim.hash() == second.sim.hash());
}

TEST_CASE("an edit made while running lands on the next tick and is part of the result") {
    Game game;
    auto id = ids(1)[0];
    wanderer(game.world, id);
    game.sim.edit(set(id, "wander.speed", 3));
    CHECK(game.world.get(id, "wander", "speed").value() == Json(1.0));
    game.sim.step();
    CHECK(game.world.get(id, "wander", "speed").value() == Json(3.0));

    CHECK(record(1, true).hash != record(1, false).hash);
}

TEST_CASE("an edit a system makes waits for the next tick") {
    Game game;
    auto id = ids(1)[0];
    wanderer(game.world, id);
    game.sim.add("rename", [id](orrery::Sim& sim) {
        if (sim.tick() == 1) sim.edit(set(id, "name", "Lantern"));
    });
    game.sim.step();
    CHECK(game.world.name(id) == "Wanderer");
    game.sim.step();
    CHECK(game.world.name(id) == "Lantern");
}

TEST_CASE("a second system under a name already taken is refused") {
    Game game;
    CHECK_THROWS_AS(game.sim.add("wander", [](orrery::Sim&) {}), std::logic_error);
}

TEST_CASE("an action nobody has pressed is held at nothing") {
    Game game;
    CHECK(game.sim.held("jump") == 0.0);
    game.sim.press("jump", 0.5);
    game.sim.step();
    CHECK(game.sim.held("jump") == 0.5);
}

TEST_CASE("an object without everything a system needs is left alone") {
    Game game(4);
    auto made = ids(2);
    game.world.create(made[0], "Drifter");
    game.world.add(made[0], "velocity");
    game.world.create(made[1], "Stuck");
    game.world.add(made[1], "transform");
    game.world.add(made[1], "wander");
    game.sim.step();
    CHECK(game.sim.random().state() == orrery::Random(4).state());
}

TEST_CASE("a recorded run plays back to the same hash twenty times") {
    auto replay = record(5);
    for (int each = 0; each < 20; each++) {
        Game game(replay.seed);
        crowd(game);
        CHECK(orrery::hex(orrery::play(game.sim, replay).value()) == replay.hash);
    }
}

TEST_CASE("playing a replay over another world is refused before the first tick") {
    auto replay = record(5);
    Game game(replay.seed);
    crowd(game);
    game.world.set(ids(1)[0], "wander", "speed", 2.0);
    const auto before = game.sim.hash();

    auto refused = orrery::play(game.sim, replay);

    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "stale");
    CHECK(refused.error().path == "start");
    CHECK(game.sim.tick() == 0);
    CHECK(game.sim.hash() == before);
}

TEST_CASE("an object made by an edit with no ID gets the same one every run") {
    auto run = [] {
        Game game(3);
        game.sim.edit({"object.create", Json::Map{{"name", "Crate"}}, "remy"});
        game.sim.step();
        return game.world.all();
    };
    CHECK(run().size() == 1);
    CHECK(run() == run());
}

TEST_CASE("a replay survives being written and read back") {
    auto replay = record(5);
    auto text = orrery::writeReplay(replay).value();
    auto read = orrery::readReplay(text);
    REQUIRE(read.ok());
    CHECK(orrery::writeReplay(read.value()).value() == text);
    Game game(read.value().seed);
    crowd(game);
    CHECK(orrery::hex(orrery::play(game.sim, read.value()).value()) == replay.hash);
}

TEST_CASE("the largest seed there is comes back from a replay file unchanged") {
    auto replay = record(std::numeric_limits<uint64_t>::max());
    auto read = orrery::readReplay(orrery::writeReplay(replay).value());
    REQUIRE(read.ok());
    CHECK(read.value().seed == std::numeric_limits<uint64_t>::max());
}

TEST_CASE("a tick rate other than 60 comes back from a replay file") {
    auto replay = record(5);
    replay.tickRate = 30;

    auto read = orrery::readReplay(orrery::writeReplay(replay).value());

    REQUIRE(read.ok());
    CHECK(read.value().tickRate == 30);
}

TEST_CASE("a replay file says its tick rate even when the rate is 60") {
    auto text = orrery::writeReplay(record(5)).value();

    CHECK(text.find("\"tickRate\": 60") != std::string::npos);
}

TEST_CASE("a recording is refused only when it's too long to be read back") {
    orrery::Random random(9);
    Replay replay{Id::make(Id::Kind::scene, random), 1, 60, 10, {}, "0123456789abcdef"};
    const auto renamed = set(ids(1)[0], "name", std::string(longName, 'a'));
    replay.start = replay.hash;

    replay.frames[0].edits = {renamed};
    auto text = orrery::writeReplay(replay);
    REQUIRE(text.ok());
    CHECK(orrery::readReplay(text.value()).ok());

    replay.frames[1].edits = {renamed};
    auto refused = orrery::writeReplay(replay);
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "invalid");
    CHECK(refused.error().path == "frames");
}

TEST_CASE("a replay file with something wrong in it is refused where the fault is") {
    const std::string good = R"("scene": "s_000000000001", "seed": 1, "tickRate": 60, "ticks": 10, )"
                             R"("hash": "0123456789abcdef", "start": "fedcba9876543210")";
    auto file = [&](const std::string& frames) { return "{" + good + ", \"frames\": " + frames + "}"; };
    // The good file with one of its values swapped.
    auto with = [&](const std::string& from, const std::string& to) {
        auto text = file("{}");
        text.replace(text.find(from), from.size(), to);
        return text;
    };

    REQUIRE(orrery::readReplay(file("{}")).ok());
    REQUIRE(orrery::readReplay(file(R"({"0": {}, "9": {"press": {"jump": 1}, "edits": []}})")).ok());

    struct Fault {
        std::string text;
        const char *code, *path;
    };
    const Fault faults[] = {
        {"{", "invalid", ""},
        {"[]", "mismatch", ""},
        {with("\"seed\"", "\"salt\""), "unknown", "salt"},
        {with("\"s_000000000001\"", "7"), "mismatch", "scene"},
        {with("s_000000000001", "s_1"), "invalid", "scene"},
        {with("s_000000000001", "e_000000000001"), "invalid", "scene"},
        {with("\"scene\": \"s_000000000001\", ", ""), "invalid", "scene"},
        {with("\"seed\": 1", "\"seed\": 1.5"), "mismatch", "seed"},
        {with("\"tickRate\": 60, ", ""), "invalid", "tickRate"},
        {with("\"tickRate\": 60", "\"tickRate\": 59.5"), "mismatch", "tickRate"},
        {with("\"tickRate\": 60", "\"tickRate\": 0"), "range", "tickRate"},
        {with("\"tickRate\": 60", "\"tickRate\": 2147483648"), "range", "tickRate"},
        {with("\"ticks\": 10", "\"ticks\": -1"), "range", "ticks"},
        {with("0123456789abcdef", "0123456789ABCDEF"), "invalid", "hash"},
        {with("0123456789abcdef", "0123"), "invalid", "hash"},
        {with(", \"start\": \"fedcba9876543210\"", ""), "invalid", "start"},
        {with("fedcba9876543210", "FEDCBA9876543210"), "invalid", "start"},
        {with("fedcba9876543210", "fedc"), "invalid", "start"},
        {with("\"fedcba9876543210\"", "7"), "mismatch", "start"},
        {file("[]"), "mismatch", "frames"},
        {file(R"({"07": {}})"), "invalid", "frames.07"},
        {file(R"({"-1": {}})"), "invalid", "frames.-1"},
        {file(R"({"10": {}})"), "range", "frames.10"},
        {file(R"({"99999999999999999999": {}})"), "range", "frames.99999999999999999999"},
        {file(R"({"1": 2})"), "mismatch", "frames.1"},
        {file(R"({"1": {"held": {}}})"), "unknown", "frames.1.held"},
        {file(R"({"1": {"press": []}})"), "mismatch", "frames.1.press"},
        {file(R"({"1": {"press": {"jump": "hard"}}})"), "mismatch", "frames.1.press.jump"},
        {file(R"({"1": {"edits": {}}})"), "mismatch", "frames.1.edits"},
        {file(R"({"1": {"edits": [3]}})"), "mismatch", "frames.1.edits.0"},
        {file(R"({"1": {"edits": [{"method": "object.list", "maker": "remy", "when": 1}]}})"), "unknown", "frames.1.edits.0.when"},
        {file(R"({"1": {"edits": [{"maker": "remy"}]}})"), "invalid", "frames.1.edits.0.method"},
        {file(R"({"1": {"edits": [{"method": "object.list", "maker": 4}]}})"), "mismatch", "frames.1.edits.0.maker"},
    };
    for (const auto& fault : faults) {
        CAPTURE(fault.text);
        auto read = orrery::readReplay(fault.text);
        REQUIRE_FALSE(read.ok());
        CHECK(read.error().code == fault.code);
        CHECK(read.error().path == fault.path);
        CHECK_FALSE(read.error().detail.empty());
    }
}

TEST_CASE("a recording with no tick rate says to record the run again") {
    const auto read = orrery::readReplay(R"({"scene": "s_000000000001", "seed": 1, "ticks": 10, "frames": {},)"
                                         R"( "hash": "0123456789abcdef", "start": "fedcba9876543210"})");

    REQUIRE_FALSE(read.ok());
    CHECK(read.error().detail == "The recording was made before recordings kept their tick rate. Record the run again.");
}

TEST_CASE("an object that wanders past its bound says so once") {
    Game game;
    auto id = ids(1)[0];
    wanderer(game.world, id);
    game.world.set(id, "wander", "bound", 0.5);
    for (int each = 0; each < 600; each++) game.sim.step();
    REQUIRE(said(game.sim, "wander.left") == 1);
    CHECK(game.sim.events()[0].tick > 0);
    CHECK(game.sim.events()[0].about == id);

    // Brought back and sent out again.
    game.world.set(id, "transform", "position", Json::List{0.0, 0.0, 0.0});
    game.world.set(id, "velocity", "linear", Json::List{0.0, 0.0, 0.0});
    game.sim.step();
    game.world.set(id, "transform", "position", Json::List{5.0, 0.0, 0.0});
    game.sim.step();
    CHECK(said(game.sim, "wander.left") == 1);
}

TEST_CASE("an edit that fails validation is dropped and recorded as an event") {
    Game game;
    auto id = ids(1)[0];
    wanderer(game.world, id);
    game.sim.edit(set(id, "wander.speed", "fast"));
    game.sim.step();

    REQUIRE(said(game.sim, "edit.refused") == 1);
    const auto& event = game.sim.events().back();
    CHECK(event.name == "edit.refused");
    CHECK(event.tick == 1);
    CHECK(event.about == id);
    CHECK(event.data["method"] == Json("object.set"));
    CHECK(event.data["maker"] == Json("remy"));
    CHECK(event.data["code"] == Json("mismatch"));
    CHECK(event.data["path"] == Json("wander.speed"));
    CHECK_FALSE(event.data["detail"].asText().empty());
    CHECK(game.world.get(id, "wander", "speed").value() == Json(1.0));

    game.sim.step();
    CHECK(game.sim.tick() == 2);
}

TEST_CASE("a prefab made and placed in one tick goes in, and a replay does the same") {
    auto made = ids(2);
    const auto lantern = Id::parse("p_000000000001").value();
    const Command make{"prefab.create", Json::Map{{"from", made[0].text()}, {"id", lantern.text()}}, "remy"};
    const Command place{"object.create", Json::Map{{"id", made[1].text()}, {"name", "Second"}, {"prefab", lantern.text()}}, "remy"};

    Game live;
    wanderer(live.world, made[0]);
    live.sim.edit(make);
    live.sim.edit(place);
    live.sim.step();

    CHECK(said(live.sim, "edit.refused") == 0);
    CHECK(live.world.has(made[1]));

    orrery::Random random(9);
    Game again;
    wanderer(again.world, made[0]);
    const auto began = orrery::hex(orrery::hash(again.world));
    const Replay replay{Id::make(Id::Kind::scene, random), 1, 60, 1, {{0, {{}, {make, place}}}}, "", began};

    CHECK(orrery::play(again.sim, replay).value() == live.sim.hash());
    CHECK(again.world.has(made[1]));
}
