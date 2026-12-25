// orrery-run runs a scene's game with no picture, alone or following a running hub. It prints what happened to stdout and
// errors to stderr, both as JSON. It exits with 0, with 1 when it can't do what was asked, and with 3 when a recording had to
// stop early.

#include "command/command.h"
#include "core/hash.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/hub.h"
#include "hub/workspace.h"
#include "link/ask.h"
#include "link/link.h"
#include "project/files.h"
#include "project/project.h"
#include "project/validate.h"
#include "sim/replay.h"
#include "sim/sample.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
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
// The exit code of a recording that had to stop before its last tick.
constexpr int cutShort = 3;

static const char* const usage =
    "orrery-run <workspace> scene=<name or ID> ticks=<n> [seed=<n>] [record=<file>] [pace=real]\n"
    "           [hub [frozen] [echo]] [sample]\n"
    "orrery-run <workspace> replay=<file> [scene=<name or ID>] [sample]\n"
    "\n"
    "hub follows the project's running hub, and needs a maker from --maker <name> or else ORRERY_MAKER.\n"
    "frozen takes the level as the hub has it at the start and follows nothing after that.\n"
    "echo prints a line for each edit, once a tick has applied it.\n"
    "A recording that loses its hub, or meets a prefab being made or placed, stops there with exit code 3.\n"
    "sample adds the velocity and wander components. A replay needs it when the recorded run had it.\n";

// What somebody typed.
struct Typed {
    std::filesystem::path workspace;
    std::string scene, record, replay, maker;
    std::optional<uint64_t> ticks, seed;
    bool real = false, hub = false, frozen = false, echo = false, sample = false;
};

// One start of a scene and the run over it. A linked run that starts over throws this away and makes another.
struct Game {
    Schema schema;
    Prefabs prefabs;
    Commands commands;
    World world{schema};
    Sim sim;
    Replay recording; // or, for a replay, what's being played
    std::vector<Problem> problems;
    std::optional<uint64_t> seq; // the hub's, that a linked run started from

    Game(const Migrations& migrations, Replay replay, int tickRate)
        : commands(schema, migrations, prefabs), sim(world, commands, prefabs, replay.seed, tickRate), recording(std::move(replay)) {}
};

// A running hub, and the scene as it gave it.
struct Joined {
    Address address;
    Start start;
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
        } else if (argument == "frozen") {
            typed.frozen = true;
        } else if (argument == "echo") {
            typed.echo = true;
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
        for (auto name : {"ticks", "seed", "record", "hub", "frozen", "echo", "pace"})
            if (given.contains(name)) return Error{"invalid", name, "A replay brings its own run. Leave that out.", "", ""};
    } else if (typed.scene.empty()) {
        return Error{"invalid", "scene", "Say which scene with scene=<name or ID>.", "", ""};
    } else if (!typed.ticks) {
        return Error{"invalid", "ticks", "Say how long to run with ticks=<n>.", "", ""};
    }
    for (auto name : {"frozen", "echo"}) {
        if (given.contains(name) && !typed.hub) {
            return Error{"invalid", name, "That only means something with a hub. Add hub.", "", ""};
        }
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

// A game with nothing in its world yet, its components registered and its settings checked.
static std::unique_ptr<Game> blank(
    const Project& project,
    Replay replay,
    bool sampled,
    const Migrations& migrations
) {
    const Json settings = project.settings("simulation", migrations);
    const auto rate = static_cast<int>(settings["tickRate"].asInt());

    auto game = std::make_unique<Game>(migrations, std::move(replay), rate);
    builtin(game->schema);
    if (sampled) {
        sample(game->schema, game->sim);
    }

    game->problems = checkSettings(project, "simulation", migrations);
    return game;
}


// A game over the scene's files, for a run with no hub and for a replay.
static Result<std::unique_ptr<Game>> load(const Project& project, Replay replay, bool sampled, const Migrations& migrations) {
    auto game = blank(project, std::move(replay), sampled, migrations);
    // After the components are registered, or a prefab that has one of them would be left out as broken.
    game->prefabs = readPrefabs(project, game->schema, migrations);

    const auto scene = game->recording.scene;
    auto loaded = gather(project, scene, game->schema, migrations, game->prefabs);
    game->problems.insert(game->problems.begin(), loaded.problems.begin(), loaded.problems.end());
    for (const auto& record : ordered(std::move(loaded.records))) {
        auto added = put(game->world, record, game->prefabs);
        if (added.ok()) continue;
        const auto& refusal = added.error();
        auto file = project.file(scene, record.id).lexically_relative(project.root());
        game->problems.push_back({platform::spell(file.generic_wstring()), 0, refusal.code, refusal.path, refusal.detail});
    }
    return game;
}


// The run that was asked for, over this scene, before anything has happened in it.
static Replay fresh(
    const Typed& typed,
    const Project& project,
    Id scene,
    const Migrations& migrations
) {
    const Json settings = project.settings("simulation", migrations);
    const auto seed = typed.seed.value_or(static_cast<uint64_t>(settings["seed"].asInt()));

    return {scene, seed, *typed.ticks, {}, "", ""};
}


// Finds the workspace's hub and reads the scene from it.
static Result<Joined> find(
    const std::filesystem::path& workspace,
    const std::string& maker,
    const std::string& scene
) {
    auto address = Address::read(workspace);
    if (!address.ok()) {
        return address.error();
    }

    if (!platform::alive(address.value().pid)) {
        return Error{"notFound", "hub", "The hub that was here has stopped. Start one, or leave hub out.", "", ""};
    }

    auto read = start(address.value().port, address.value().token, maker, scene);
    if (!read.ok()) {
        return read.error();
    }

    return Joined{address.value(), std::move(read.value())};
}


// A game over the scene as the hub holds it. No scene, object or prefab file is read.
static Result<std::unique_ptr<Game>> join(
    const Typed& typed,
    const Project& project,
    const Start& from,
    const Migrations& migrations
) {
    auto replay = fresh(typed, project, from.scene, migrations);
    auto game = blank(project, std::move(replay), typed.sample, migrations);

    auto filled = fill(game->world, from.objects, migrations);
    if (!filled.ok()) {
        return filled.error();
    }

    game->seq = from.seq;
    game->recording.start = hex(hash(game->world));
    return game;
}


// Why a run can't go on from what its link gave, if it can't: the link is lost, or a change needs
// the scene read again.
static std::optional<Error> ended(const Result<std::vector<Change>>& taken, Id scene) {
    if (!taken.ok()) {
        return taken.error();
    }

    // The whole batch is looked through before any of it is fed. A recording that stops here would
    // otherwise hold edits at a tick it never reached, and couldn't be read back.
    auto restarts = [&](const Change& change) { return reach(change, scene) == Reach::restart; };
    if (std::ranges::any_of(taken.value(), restarts)) {
        return Error{"conflict",
                     "record",
                     "A prefab was made or placed, and a recording can't take that in. It stops here.",
                     "",
                     ""};
    }

    return {};
}


// Puts what a hub applied into the run, and into the recording under the same tick. Gives back the
// seqs of the edits it put in.
static std::vector<uint64_t> feed(Game& game, std::vector<Change> changes) {
    std::vector<uint64_t> fed;

    for (auto& change : changes) {
        if (reach(change, game.recording.scene) != Reach::world) {
            continue;
        }

        // The hub has already judged expect, and a system here may have moved the value since.
        if (change.method == "object.set") {
            change.params.erase("expect");
        }

        Command command{std::move(change.method), std::move(change.params), std::move(change.maker)};
        game.recording.frames[game.sim.tick()].edits.push_back(command);
        game.sim.edit(std::move(command));
        fed.push_back(change.seq);
    }

    return fed;
}


// Prints one line while the run goes on, at once, as somebody may be timing it.
static void tell(const std::string& line) {
    std::fputs((line + "\n").c_str(), stdout);
    std::fflush(stdout);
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
    Json said = Json::Map{{"ticks", game.sim.tick()},
                          {"hash", hex(game.sim.hash())},
                          {"world", hex(hash(game.world))},
                          {"events", std::move(events)},
                          {"edits", edits},
                          {"problems", listed(game.problems)}};
    if (game.seq) said["seq"] = *game.seq;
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
    // A refused replay prints too, as its problems may be why the level is another one.
    print(run);
    if (!played.ok()) return refuse(played.error());
    const auto got = hex(played.value());
    if (got == run.recording.hash) return 0;
    return refuse({"mismatch", "hash", "The replay didn't come out as the recorded run did.", run.recording.hash, got});
}

// Prints the run and writes its recording. cut is why it stopped early, if it did. Gives back the
// exit code.
static int finish(Game& game, const std::string& record, const std::optional<Error>& cut) {
    print(game);
    if (record.empty()) {
        return 0;
    }

    // A run cut short is recorded up to where it stopped.
    game.recording.ticks = game.sim.tick();
    game.recording.hash = hex(game.sim.hash());
    const auto text = writeReplay(game.recording);
    if (!text.ok()) {
        return refuse(text.error());
    }

    std::ofstream out(std::filesystem::path(record), std::ios::binary);
    out << text.value();
    out.close();
    if (!out) {
        return refuse({"invalid", "record", "The recording couldn't be written there.", "", record});
    }

    if (!cut) {
        return 0;
    }

    refuse(*cut);
    return cutShort;
}


// Runs a game to its last tick, following the project's hub if asked to. Gives back the exit code.
static int run(const Typed& typed, const Project& project, const Migrations& migrations) {
    // A name of its own, as the hub counts whoever asks for changes as having seen them, and hands
    // that maker its notices.
    const auto maker = typed.maker + ".run";
    const bool following = typed.hub && !typed.frozen;

    std::unique_ptr<Game> game;
    Address address{};
    std::optional<Link> link;

    if (typed.hub) {
        auto joined = find(typed.workspace, maker, typed.scene);
        if (!joined.ok()) {
            return refuse(joined.error());
        }

        auto built = join(typed, project, joined.value().start, migrations);
        if (!built.ok()) {
            return refuse(built.error());
        }

        game = std::move(built.value());
        address = joined.value().address;
        if (following) {
            link.emplace(address.port, address.token, *game->seq, maker);
        }
    } else {
        auto scene = named(project, typed.scene, migrations);
        if (!scene.ok()) {
            return refuse(scene.error());
        }

        auto loaded = load(project, fresh(typed, project, scene.value(), migrations), typed.sample,
                           migrations);
        if (!loaded.ok()) {
            return refuse(loaded.error());
        }

        game = std::move(loaded.value());
        game->recording.start = hex(hash(game->world));
    }

    // For pacing and for finding a hub, and the sim never sees either.
    double started = platform::now();
    double look = 0;
    bool unsaid = false; // a link was let go, and nothing has been said about its hub
    std::optional<Error> cut;

    while (game->sim.tick() < *typed.ticks) {
        if (typed.real) {
            const auto passed = static_cast<double>(game->sim.tick()) * game->sim.seconds();
            const std::chrono::duration<double> wait(started + passed - platform::now());
            std::this_thread::sleep_for(wait);
        }

        std::vector<uint64_t> fed;
        if (link) {
            auto taken = link->take();
            auto why = ended(taken, game->recording.scene);
            if (!why) {
                fed = feed(*game, std::move(taken.value()));
            } else if (!typed.record.empty()) {
                // A fresh start can't go into a replay.
                cut = why;
                break;
            } else {
                link.reset();
                unsaid = true;
                look = 0;
            }
        }

        if (following && !link && platform::now() >= look) {
            auto joined = find(typed.workspace, maker, game->recording.scene.text());
            if (joined.ok()) {
                auto built = join(typed, project, joined.value().start, migrations);
                if (!built.ok()) {
                    return refuse(built.error());
                }

                game = std::move(built.value());
                address = joined.value().address;
                link.emplace(address.port, address.token, *game->seq, maker);
                unsaid = false;
                started = platform::now();
                continue;
            }

            // Waiting mends what's wrong with a hub, and not what's wrong with the scene.
            if (joined.error().path == "scene") {
                return refuse(joined.error());
            }

            if (unsaid) {
                tell(R"({"hub": "gone"})");
                unsaid = false;
            }

            look = platform::now() + lookPause;
        }

        game->sim.step();

        if (typed.echo) {
            for (auto seq : fed) {
                tell(std::format(R"({{"edit": {}, "tick": {}}})", seq, game->sim.tick()));
            }
        }
    }

    // The link may not have noticed yet that its hub has gone, so that hub is asked once more.
    if (following && !cut &&
        (!link || !ask(address.port, address.token, {"status", Json::Map(), maker}).ok())) {
        auto words = "The hub went away. Changes made after that aren't in this run.";
        game->problems.push_back({".orrery/hub.json", 0, "notFound", "", words});
    }

    return finish(*game, typed.record, cut);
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
