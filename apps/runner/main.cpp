// orrery-run runs a scene's game with no picture, alone or following a running hub. It prints what happened to stdout and
// errors to stderr, both as JSON, and it exits with 0 or 1.

#include "command/command.h"
#include "core/hash.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/hub.h"
#include "hub/workspace.h"
#include "link/ask.h"
#include "link/link.h"
#include "project/project.h"
#include "project/validate.h"
#include "sim/replay.h"
#include "sim/sample.h"

#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

using namespace orrery;

// In s, how often a run whose hub has gone looks for another.
constexpr double lookPause = 0.1;

static const char* const usage =
    "orrery-run <workspace> scene=<name or ID> ticks=<n> [seed=<n>] [record=<file>] [pace=real] [hub] [sample]\n"
    "orrery-run <workspace> replay=<file> [scene=<name or ID>] [sample]\n"
    "\n"
    "hub follows the project's running hub, and needs a maker from --maker <name> or else ORRERY_MAKER.\n"
    "sample adds the velocity and wander components. A replay needs it when the recorded run had it.\n";

// What somebody typed.
struct Typed {
    std::filesystem::path workspace;
    std::string scene, record, replay, maker;
    std::optional<uint64_t> ticks, seed;
    bool real = false, hub = false, sample = false;
};

// One load of a scene and the run over it. A linked run that starts over throws this away and makes another.
struct Game {
    Schema schema;
    Prefabs prefabs;
    Commands commands;
    World world{schema};
    Sim sim;
    Replay recording; // or, for a replay, what's being played
    std::vector<Problem> problems;

    Game(const Migrations& migrations, Replay replay, int tickRate)
        : commands(schema, migrations, prefabs), sim(world, commands, prefabs, replay.seed, tickRate), recording(std::move(replay)) {}
};

// A running hub, and how far it had got when it was asked.
struct Found {
    Address address;
    uint64_t seq;
};

static Result<uint64_t> number(const std::string& name, const std::string& value) {
    if (value.starts_with("-")) return Error{"range", name, "That can't be below 0.", "0 or more", value};
    uint64_t read = 0;
    auto got = std::from_chars(value.data(), value.data() + value.size(), read);
    if (got.ec != std::errc() || got.ptr != value.data() + value.size())
        return Error{"invalid", name, "That has to be a whole number.", "a whole number", value};
    return read;
}

static Result<Typed> split(int argc, char** argv) {
    Typed typed;
    typed.workspace = argv[1];
    std::set<std::string> given;
    for (int each = 2; each < argc; each++) {
        const std::string argument = argv[each];
        const auto equals = argument.find('=');
        const auto name = argument.substr(0, equals);
        const auto value = equals == std::string::npos ? "" : argument.substr(equals + 1);
        if (!given.insert(name).second) return Error{"invalid", name, "Give that once.", "", argument};

        if (argument == "hub") {
            typed.hub = true;
        } else if (argument == "sample") {
            typed.sample = true;
        } else if (argument == "--maker") {
            if (each + 1 == argc || std::string_view(argv[each + 1]).starts_with("--"))
                return Error{"invalid", "--maker", "Give --maker a name after it.", "--maker <name>", ""};
            typed.maker = argv[++each];
        } else if (equals == std::string::npos ||
                   (name != "scene" && name != "ticks" && name != "seed" && name != "record" && name != "replay" && name != "pace")) {
            return Error{"unknown", argument, "orrery-run takes nothing by that name. Run it with no arguments to see what it takes.", "",
                         ""};
        } else if (value.empty()) {
            return Error{"invalid", name, "Put a value after the =.", "", argument};
        } else if (name == "scene") {
            typed.scene = value;
        } else if (name == "record") {
            typed.record = value;
        } else if (name == "replay") {
            typed.replay = value;
        } else if (name == "pace") {
            if (value != "real") return Error{"invalid", name, "The one pace to ask for is real.", "real", value};
            typed.real = true;
        } else {
            auto read = number(name, value);
            if (!read.ok()) return read.error();
            (name == "ticks" ? typed.ticks : typed.seed) = read.value();
        }
    }

    if (!given.contains("--maker")) {
#pragma warning(suppress : 4996) // getenv is unsafe only beside something that changes the environment, and nothing here does
        if (auto set = std::getenv("ORRERY_MAKER")) typed.maker = set;
    }

    if (!typed.replay.empty()) {
        for (auto name : {"ticks", "seed", "record", "hub", "pace"})
            if (given.contains(name)) return Error{"invalid", name, "A replay brings its own run. Leave that out.", "", ""};
    } else if (typed.scene.empty()) {
        return Error{"invalid", "scene", "Say which scene with scene=<name or ID>.", "", ""};
    } else if (!typed.ticks) {
        return Error{"invalid", "ticks", "Say how long to run with ticks=<n>.", "", ""};
    }
    if (typed.hub && typed.maker.empty())
        return Error{"invalid", "maker", "A hub has to know who's asking. Add --maker <name>, or set ORRERY_MAKER.", "", ""};
    return typed;
}

// The same rule and words as the hub's, so that a scene goes by the same name in both.
static Result<Id> named(const Project& project, const std::string& scene, const Migrations& migrations) {
    std::vector<Id> found;
    for (const auto& each : project.scenes(migrations)) {
        if (each.id.text() == scene) return each.id;
        if (each.name == scene) found.push_back(each.id);
    }
    if (found.empty()) return Error{"notFound", "scene", "No scene has that ID or name. scene.list gives them.", "", scene};
    if (found.size() > 1) return Error{"invalid", "scene", "More than one scene has that name. Use the scene's ID.", "a scene's ID", scene};
    return found.front();
}

static Result<std::unique_ptr<Game>> load(const Project& project, Replay replay, bool sampled, const Migrations& migrations) {
    const Json settings = project.settings("simulation", migrations);
    const auto rate = static_cast<int>(settings["tickRate"].asInt());

    auto game = std::make_unique<Game>(migrations, std::move(replay), rate);
    builtin(game->schema);
    if (sampled) sample(game->schema, game->sim);
    // After the components are registered, or a prefab that has one of them would be left out as broken.
    game->prefabs = readPrefabs(project, game->schema, migrations);

    const auto scene = game->recording.scene;
    auto loaded = gather(project, scene, game->schema, migrations, game->prefabs);
    game->problems = std::move(loaded.problems);
    const auto ignored = checkSettings(project, "simulation", migrations);
    game->problems.insert(game->problems.end(), ignored.begin(), ignored.end());
    for (const auto& record : ordered(std::move(loaded.records))) {
        auto added = put(game->world, record, game->prefabs);
        if (added.ok()) continue;
        const auto& refusal = added.error();
        auto file = project.file(scene, record.id).lexically_relative(project.root());
        game->problems.push_back({platform::spell(file.generic_wstring()), 0, refusal.code, refusal.path, refusal.detail});
    }
    return game;
}

static Result<Found> find(const std::filesystem::path& workspace, const std::string& maker) {
    auto address = Address::read(workspace);
    if (!address.ok()) return address.error();
    if (!platform::alive(address.value().pid))
        return Error{"notFound", "hub", "The hub that was here has stopped. Start one, or leave hub out.", "", ""};
    auto status = ask(address.value().port, address.value().token, {"status", Json::Map(), maker});
    if (!status.ok()) return status.error();
    return Found{address.value(), static_cast<uint64_t>(std::as_const(status.value())["seq"].asInt())};
}

// Puts what a hub applied into the run, and into the recording under the same tick.
static void feed(Game& game, const Project& project, std::vector<Change> changes, const Migrations& migrations) {
    for (auto& change : changes) {
        if (change.scene != game.recording.scene) {
            // Prefabs belong to the whole project, and a replay reads this one's file at load, so the run has to have it too.
            // One that can't be read is left out, and placing it is then refused.
            if (change.method == "prefab.create") {
                const auto id = Id::parse(std::as_const(change.params)["id"].asText());
                if (!id.ok()) continue;
                auto prefab = project.prefab(id.value(), game.schema, migrations);
                if (prefab.ok()) game.prefabs.emplace(id.value(), std::move(prefab.value()));
            }
            continue;
        }
        // The hub has already judged expect, and a system here may have moved the value since.
        if (change.method == "object.set") change.params.erase("expect");
        Command command{std::move(change.method), std::move(change.params), std::move(change.maker)};
        game.recording.frames[game.sim.tick()].edits.push_back(command);
        game.sim.edit(std::move(command));
    }
}

static void print(const Game& game) {
    Json::List events;
    int64_t edits = 0;
    for (const auto& [tick, frame] : game.recording.frames) edits += static_cast<int64_t>(frame.edits.size());
    for (const auto& event : game.sim.events()) {
        if (event.name == "edit.refused") edits--;
        events.push_back(Json::Map{
            {"tick", event.tick}, {"name", event.name}, {"about", event.about ? Json(event.about.text()) : Json()}, {"data", event.data}});
    }
    const Json said = Json::Map{{"ticks", game.sim.tick()},
                                {"hash", hex(game.sim.hash())},
                                {"events", std::move(events)},
                                {"edits", edits},
                                {"problems", listed(game.problems)}};
    std::fputs(write(said).c_str(), stdout);
}

static int refuse(const Error& error) {
    const Json said =
        Json::Map{{"code", error.code}, {"path", error.path}, {"detail", error.detail}, {"want", error.want}, {"got", error.got}};
    std::fputs(write(said).c_str(), stderr);
    return 1;
}

static int playBack(const Typed& typed, const Project& project, const Migrations& migrations) {
    std::ifstream in(std::filesystem::path(typed.replay), std::ios::binary);
    if (!in) return refuse({"notFound", "replay", "That file couldn't be opened.", "", typed.replay});
    // One byte more than parse reads, so that it refuses a longer file and no more of it is held.
    std::string text(textLimit + 1, '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<size_t>(in.gcount()));
    auto replay = readReplay(text);
    if (!replay.ok()) return refuse(replay.error());

    auto scene = named(project, replay.value().scene.text(), migrations);
    if (!scene.ok()) return refuse(scene.error());
    if (!typed.scene.empty()) {
        auto wanted = named(project, typed.scene, migrations);
        if (!wanted.ok()) return refuse(wanted.error());
        if (wanted.value() != scene.value())
            return refuse(
                {"mismatch", "scene", "The replay is of another scene. Leave scene out.", scene.value().text(), wanted.value().text()});
    }

    auto game = load(project, std::move(replay.value()), typed.sample, migrations);
    if (!game.ok()) return refuse(game.error());
    Game& run = *game.value();
    const auto played = play(run.sim, run.recording);
    if (!played.ok()) return refuse(played.error());
    const auto got = hex(played.value());
    print(run);
    if (got == run.recording.hash) return 0;
    return refuse({"mismatch", "hash", "The replay didn't come out as the recorded run did.", run.recording.hash, got});
}

static int run(const Typed& typed, const Project& project, const Migrations& migrations) {
    auto scene = named(project, typed.scene, migrations);
    if (!scene.ok()) return refuse(scene.error());
    const Json settings = project.settings("simulation", migrations);
    const auto seed = typed.seed.value_or(static_cast<uint64_t>(settings["seed"].asInt()));
    const auto ticks = *typed.ticks;
    const Replay fresh{scene.value(), seed, ticks, {}, ""};
    // A name of its own, as the hub counts whoever asks for changes as having seen them, and hands that maker its notices.
    const auto maker = typed.maker + ".run";

    // The hub is asked how far it has got before the files are read. A change that lands in between is then in the files and
    // comes again through the link, which does no harm. The other way round it would be lost.
    std::optional<Found> found;
    if (typed.hub) {
        auto there = find(typed.workspace, maker);
        if (!there.ok()) return refuse(there.error());
        found = there.value();
    }
    auto loaded = load(project, fresh, typed.sample, migrations);
    if (!loaded.ok()) return refuse(loaded.error());
    auto game = std::move(loaded.value());
    game->recording.start = hex(hash(game->world));
    std::optional<Link> link;
    if (found) link.emplace(found->address.port, found->address.token, found->seq, maker);

    double started = platform::now(), look = 0; // for pacing and for finding a hub, and the sim never sees either
    while (game->sim.tick() < ticks) {
        if (typed.real) {
            const double due = started + static_cast<double>(game->sim.tick()) * game->sim.seconds();
            std::this_thread::sleep_for(std::chrono::duration<double>(due - platform::now()));
        }

        if (link) {
            auto changes = link->take();
            if (changes.ok())
                feed(*game, project, std::move(changes.value()), migrations);
            else
                link.reset();
        } else if (typed.hub && platform::now() >= look) {
            // A run that carried on from the middle couldn't be replayed, so with a hub back it starts over.
            if (auto there = find(typed.workspace, maker); there.ok()) {
                auto again = load(project, fresh, typed.sample, migrations);
                if (!again.ok()) return refuse(again.error());
                game = std::move(again.value());
                game->recording.start = hex(hash(game->world));
                found = there.value();
                link.emplace(found->address.port, found->address.token, found->seq, maker);
                started = platform::now();
                continue;
            }
            look = platform::now() + lookPause;
        }
        game->sim.step();
    }

    // The link may not have noticed yet that its hub has gone, so that hub is asked once more.
    if (typed.hub && (!link || !ask(found->address.port, found->address.token, {"status", Json::Map(), maker}).ok()))
        game->problems.push_back({".orrery/hub.json", 0, "notFound", "", "The hub went away. Changes made after that aren't in this run."});
    print(*game);
    if (typed.record.empty()) return 0;

    game->recording.hash = hex(game->sim.hash());
    const auto text = writeReplay(game->recording);
    if (!text.ok()) return refuse(text.error());
    std::ofstream out(std::filesystem::path(typed.record), std::ios::binary);
    out << text.value();
    out.close();
    if (!out) return refuse({"invalid", "record", "The recording couldn't be written there.", "", typed.record});
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fputs(usage, stderr);
        return 1;
    }
    auto typed = split(argc, argv);
    if (!typed.ok()) return refuse(typed.error());
    auto project = Project::open(typed.value().workspace);
    if (!project.ok()) return refuse(project.error());

    Migrations migrations;
    if (!typed.value().replay.empty()) return playBack(typed.value(), project.value(), migrations);
    return run(typed.value(), project.value(), migrations);
}
