// orrery-run runs a scene's game with no window, alone or following a running hub, takes the captures asked of it and draws
// saved shaders again. It prints what happened to stdout and errors to stderr, both as JSON. It exits with 0, with 1 when it
// can't do what was asked, with 2 when there's no graphics card to draw on, and with 3 when a recording had to stop early.
// What Direct3D's debug layer said about a capture or a reload goes to stderr as it is, and turns a 0 into a 1.

#include "capture.h"
#include "follow.h"
#include "game.h"
#include "reload.h"

#include "command/command.h"
#include "core/hash.h"
#include "core/platform.h"
#include "hub/hub.h"
#include "hub/workspace.h"
#include "link/ask.h"
#include "link/link.h"
#include "project/project.h"
#include "project/validate.h"
#include "render/direct3d.h"
#include "sim/replay.h"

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
using namespace orrery::runner;

// In s, how often a run whose hub has gone looks for another.
constexpr double lookPause = 0.1;
// The exit code of a capture with no graphics card to take it.
constexpr int noCard = 2;
// The exit code of a recording that had to stop before its last tick.
constexpr int cutShort = 3;
// In pixels, the fewest and the most a side of a capture has. They're the renderer's own, checked here
// so that a size is refused before a card is opened.
constexpr uint64_t smallestSide = 16, largestSide = 8192;

static const char* const usage = "orrery-run <workspace> scene=<name or ID> ticks=<n> [seed=<n>] [record=<file>] [pace=real]\n"
                                 "           [hub [frozen] [echo]] [sample]\n"
                                 "           [capture=<file.png> camera=<name or ID> size=<width>x<height> [at=<tick>[,<tick>...]]]\n"
                                 "           [reload camera=<name or ID> size=<width>x<height>]\n"
                                 "orrery-run <workspace> replay=<file> [scene=<name or ID>] [sample]\n"
                                 "\n"
                                 "hub follows the project's running hub, and needs a maker from --maker <name> or else ORRERY_MAKER.\n"
                                 "frozen takes the level as the hub has it at the start and follows nothing after that.\n"
                                 "echo prints a line for each edit, once a tick has applied it.\n"
                                 "A recording that loses its hub, or meets a prefab being made or placed, stops there with exit code 3.\n"
                                 "sample adds the velocity and wander components. A replay needs it when the recorded run had it.\n"
                                 "capture takes a picture from a camera after the last tick, or after each tick in at, where 0 is the\n"
                                 "level before anything has moved. Several ticks put each one in its file's name, as shot-5.png. A\n"
                                 "capture's drawn is the ms from it being due to its pixels being in memory, and its ms goes on to\n"
                                 "its file being in place. The first one's has opening the graphics card in both.\n"
                                 "reload prints a line when it's ready, then looks for saved shaders four times a second. It prints a\n"
                                 "line for a frame drawn with one, or for one that won't compile. With no graphics card for either, the\n"
                                 "exit code is 2.\n"
                                 "With ORRERY_GRAPHICS_DEBUG=1, what Direct3D says of either is printed and fails the run.\n";

// What somebody typed.
struct Typed {
    std::filesystem::path workspace;
    std::string scene, record, replay, maker;
    std::optional<uint64_t> ticks, seed;
    bool real = false, hub = false, frozen = false, echo = false, sample = false, reload = false;
    std::string capture, camera, size, at;
    platform::Sides sides; // what size says
    std::optional<Shots> shots;
};

static Result<uint64_t> number(const std::string& name, const std::string& value) {
    if (value.starts_with("-")) return Error{"range", name, "That can't be below 0.", "0 or more", value};
    uint64_t read = 0;
    auto got = std::from_chars(value.data(), value.data() + value.size(), read);
    if (got.ec != std::errc() || got.ptr != value.data() + value.size())
        return Error{"invalid", name, "That has to be a whole number.", "a whole number", value};
    return read;
}

// The two sides that size asks a picture to have.
static Result<platform::Sides> sized(const std::string& size) {
    const auto cross = size.find('x');
    if (cross == std::string::npos) {
        return Error{"invalid", "size", "Give the size as a width, an x and a height.", "<width>x<height>", size};
    }
    auto width = number("size", size.substr(0, cross));
    if (!width.ok()) {
        return width.error();
    }
    auto height = number("size", size.substr(cross + 1));
    if (!height.ok()) {
        return height.error();
    }
    for (auto side : {width.value(), height.value()}) {
        if (side < smallestSide || side > largestSide) {
            auto want = std::to_string(smallestSide) + " to " + std::to_string(largestSide);
            return Error{"range", "size", "That side of a capture is too short or too long.", want, std::to_string(side)};
        }
    }
    return platform::Sides{static_cast<int>(width.value()), static_cast<int>(height.value())};
}


// The captures that capture, camera, size and at ask for, over a run of this many ticks. The camera
// isn't checked here, as that takes the level.
static Result<Shots> pictured(const Typed& typed, uint64_t last) {
    Shots shots;
    shots.camera = typed.camera;
    shots.width = typed.sides.width;
    shots.height = typed.sides.height;

    std::error_code unknown;
    shots.file = std::filesystem::absolute(typed.capture, unknown);
    if (unknown || shots.file.extension() != ".png") {
        return Error{"invalid", "capture", "A capture is a PNG. End its name in .png.", "a .png file", typed.capture};
    }
    if (!std::filesystem::is_directory(shots.file.parent_path(), unknown)) {
        return Error{"notFound", "capture", "The folder for that file isn't there. Make it first.", "", typed.capture};
    }

    if (typed.at.empty()) {
        shots.ticks = {last};
        return shots;
    }
    for (size_t from = 0; from <= typed.at.size();) {
        const auto comma = std::min(typed.at.find(',', from), typed.at.size());
        auto tick = number("at", typed.at.substr(from, comma - from));
        if (!tick.ok()) {
            return tick.error();
        }
        if (tick.value() > last) {
            return Error{"range", "at", "The run ends before that tick. Ask for more ticks, or an earlier one.",
                         "at most " + std::to_string(last), std::to_string(tick.value())};
        }

        shots.ticks.insert(tick.value());
        from = comma + 1;
    }
    return shots;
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
        } else if (argument == "reload") {
            typed.reload = true;
        } else if (argument == "--maker") {
            if (each + 1 == argc || std::string_view(argv[each + 1]).starts_with("--"))
                return Error{"invalid", "--maker", "Give --maker a name after it.", "--maker <name>", ""};
            typed.maker = argv[++each];
        } else if (equals == std::string::npos ||
                   (name != "scene" && name != "ticks" && name != "seed" && name != "record" && name != "replay" && name != "pace" &&
                    name != "capture" && name != "camera" && name != "size" && name != "at")) {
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
        } else if (name == "capture") {
            typed.capture = value;
        } else if (name == "camera") {
            typed.camera = value;
        } else if (name == "size") {
            typed.size = value;
        } else if (name == "at") {
            typed.at = value;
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
        for (auto name : {"ticks", "seed", "record", "hub", "frozen", "echo", "pace", "capture", "camera", "size", "at", "reload"})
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

    const bool capture = given.contains("capture");
    if (typed.reload && capture) {
        return Error{"invalid", "reload", "A run takes captures or reloads shaders. Leave one out.", "", ""};
    }
    for (auto name : {"camera", "size"}) {
        if (given.contains(name) && !capture && !typed.reload) {
            auto words = "That only means something with a picture. Add capture=<file.png> or reload.";
            return Error{"invalid", name, words, "", ""};
        }
    }
    if (given.contains("at") && !capture) {
        return Error{"invalid", "at", "That only means something with capture. Add capture=<file.png>.", "", ""};
    }
    if (!capture && !typed.reload) {
        return typed;
    }

    if (!given.contains("camera")) {
        return Error{"invalid", "camera", "Say which camera to look through with camera=<name or ID>.", "", ""};
    }
    if (!given.contains("size")) {
        return Error{"invalid", "size", "Say how big a picture to draw with size=<width>x<height>.", "", ""};
    }
    auto sides = sized(typed.size);
    if (!sides.ok()) {
        return sides.error();
    }
    typed.sides = sides.value();

    if (capture) {
        // A replay has been refused all of these above, so there are ticks.
        auto shots = pictured(typed, *typed.ticks);
        if (!shots.ok()) {
            return shots.error();
        }
        typed.shots = std::move(shots.value());
    }
    return typed;
}

// The run that was asked for, over this scene, before anything has happened in it.
static Replay fresh(const Typed& typed, const Project& project, Id scene, const Migrations& migrations) {
    const Json settings = project.settings("simulation", migrations);
    const auto seed = typed.seed.value_or(static_cast<uint64_t>(settings["seed"].asInt()));
    const auto rate = static_cast<int>(settings["tickRate"].asInt());

    return {scene, seed, rate, *typed.ticks, {}, "", ""};
}


// Prints one line while the run goes on, at once, as somebody may be timing it.
static void tell(const std::string& line) {
    std::fputs((line + "\n").c_str(), stdout);
    std::fflush(stdout);
}


// Prints the run's document. captures is null for a run that was asked for none.
static void print(const Game& game, const Captures* captures) {
    Json::List events;
    int64_t edits = 0;
    for (const auto& [tick, frame] : game.recording.frames) edits += static_cast<int64_t>(frame.edits.size());
    for (const auto& event : game.sim.events()) {
        if (event.name == "edit.refused") edits--;
        events.push_back(Json::Map{
            {"tick", event.tick}, {"name", event.name}, {"about", event.about ? Json(event.about.text()) : Json()}, {"data", event.data}});
    }
    Json said = Json::Map{
        {"ticks", game.sim.tick()}, {"hash", hex(game.sim.hash())},     {"world", hex(hash(game.world))}, {"events", std::move(events)},
        {"edits", edits},           {"problems", listed(game.problems)}};
    if (game.seq) said["seq"] = *game.seq;
    if (captures) captures->tell(said);
    std::fputs(write(said).c_str(), stdout);
}

static int refuse(const Error& error) {
    const Json said =
        Json::Map{{"code", error.code}, {"path", error.path}, {"detail", error.detail}, {"want", error.want}, {"got", error.got}};
    std::fputs(write(said).c_str(), stderr);
    return error.code == "notFound" && error.path == "gpu" ? noCard : 1;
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

    // The recording's rate is the one that was run. Somebody who changed the project's is told.
    const auto rate = project.settings("simulation", migrations)["tickRate"].asInt();
    const int recorded = run.recording.tickRate;
    if (rate != recorded) {
        auto words = std::format("The recording was made at {} ticks a second, so it plays back at {} and not at the project's {}.",
                                 recorded, recorded, rate);
        run.problems.push_back({"settings/simulation.json", 0, "mismatch", "tickRate", words});
    }

    // A refused replay prints too, as its problems may be why the level is another one.
    print(run, nullptr);
    if (!played.ok()) return refuse(played.error());
    const auto got = hex(played.value());
    if (got == run.recording.hash) return 0;
    return refuse({"mismatch", "hash", "The replay didn't come out as the recorded run did.", run.recording.hash, got});
}

// Prints the run and writes its recording. cut is why it stopped early, if it did. Gives back the
// exit code.
static int finish(Game& game, const Captures* captures, const std::string& record, const std::optional<Error>& cut) {
    print(game, captures);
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

        const Start& from = joined.value().start;
        auto built = join(project, fresh(typed, project, from.scene, migrations), typed.sample, from, joined.value().problems, migrations);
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

        auto loaded = load(project, fresh(typed, project, scene.value(), migrations), typed.sample, migrations);
        if (!loaded.ok()) {
            return refuse(loaded.error());
        }

        game = std::move(loaded.value());
        game->recording.start = hex(hash(game->world));
    }

    // The camera is looked for now, so that a wrong one is refused before the run.
    std::optional<Captures> captures;
    if (typed.shots) {
        captures.emplace(*typed.shots, project, migrations);
        auto checked = captures->check(game->world);
        if (!checked.ok()) {
            return refuse(checked.error());
        }
    }

    std::optional<Reload> reload;
    if (typed.reload) {
        reload.emplace(typed.camera, typed.sides, project, migrations);
    }

    // For pacing and for finding a hub, and the sim never sees either.
    double started = platform::now();
    double look = 0;
    bool unsaid = false; // a link was let go, and nothing has been said about its hub
    std::optional<Error> cut;

    while (true) {
        // Here, so that tick 0 is pictured before anything has moved and the last tick after it has.
        if (captures) {
            auto taken = captures->take(game->world, game->sim.tick());
            if (!taken.ok()) {
                return refuse(taken.error());
            }
        }
        // The first look, on the first tick, opens the card, and a wrong camera is refused there.
        if (reload) {
            auto looked = reload->look(game->world);
            if (!looked.ok()) {
                return refuse(looked.error());
            }
            if (looked.value()) {
                tell(*looked.value());
            }
        }
        if (game->sim.tick() >= *typed.ticks) {
            break;
        }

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
                const Start& from = joined.value().start;
                auto built =
                    join(project, fresh(typed, project, from.scene, migrations), typed.sample, from, joined.value().problems, migrations);
                if (!built.ok()) {
                    return refuse(built.error());
                }

                game = std::move(built.value());
                address = joined.value().address;
                link.emplace(address.port, address.token, *game->seq, maker);
                unsaid = false;
                started = platform::now();
                // The run is back at tick 0, and what it had pictured is taken again.
                if (captures) {
                    captures->forget();
                }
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
    if (following && !cut && (!link || !ask(address.port, address.token, {"status", Json::Map(), maker}).ok())) {
        auto words = "The hub went away. Changes made after that aren't in this run.";
        game->problems.push_back({".orrery/hub.json", 0, "notFound", "", words});
    }

    return finish(*game, captures ? &*captures : nullptr, typed.record, cut);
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
    int code = run(typed.value(), project.value(), migrations);

    // Asked once run has returned and closed the renderer, as the debug layer then reports what's
    // still alive. Only of a run that draws, as asking can load Direct3D.
    if (typed.value().shots || typed.value().reload) {
        for (const auto& message : render::direct3d::said()) {
            std::fprintf(stderr, "%s\n", message.c_str());

            // 2 and 3 already say what went wrong.
            if (code == 0) {
                code = 1;
            }
        }
    }

    return code;
}
