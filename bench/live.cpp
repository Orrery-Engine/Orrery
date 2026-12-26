// How long a change takes to reach a running game, from sending it to the tick that took it in.

#include "bench/bench.h"
#include "bench/scene.h"
#include "bench/served.h"
#include "core/json.h"
#include "core/platform.h"
#include "link/ask.h"

#include <chrono>
#include <map>
#include <optional>
#include <system_error>
#include <thread>

namespace orrery::bench {

// The project the game runs, from the repository's root, and its scene with a Lamp in it.
static const std::filesystem::path sample = "samples/minimal";
constexpr const char* scene = "Room";

// The edits that are timed.
constexpr int edits = 100;
// In s, from one send to the next: 50 ms and a hundredth of a tick at 60 a second. 50 ms is three
// ticks exactly, so with that every edit would land at the same point in a tick, and which point
// would be down to when the game happened to start. The extra walks the sends across one whole tick.
constexpr double gap = 0.05 + 1.0 / 60 / 100;
// The ticks the game runs for, 15 s of them, which outlasts the hundred sends.
constexpr int ticks = 900;

// In s, how long the game gets to take its first edit in, and how long each try waits for it.
constexpr double linkLimit = 10;
constexpr double linkPause = 0.1;
// In s, how long the game may print nothing before it's taken to be stuck, and then to end.
constexpr double quietLimit = 30;
constexpr double exitLimit = 10;


// Copies the sample, leaving out any .orrery that somebody's hub has left in it.
static Result<Ok> copy(const std::filesystem::path& to) {
    std::error_code failed;
    std::filesystem::create_directories(to, failed);

    for (const auto& each : std::filesystem::directory_iterator(sample, failed)) {
        if (each.path().filename() == ".orrery") {
            continue;
        }

        auto options = std::filesystem::copy_options::recursive;
        std::filesystem::copy(each.path(), to / each.path().filename(), options, failed);
        if (failed) {
            break;
        }
    }

    if (failed) {
        return Error{"invalid", "samples/minimal", "The sample couldn't be copied.", "", failed.message()};
    }

    return Ok{};
}


// The ID of the object called Lamp.
static Result<std::string> findLamp(const Address& address) {
    Command command{"object.list", Json::Map{{"scene", scene}}, "bench"};
    auto answer = ask(address.port, address.token, command);
    if (!answer.ok()) {
        return answer.error();
    }

    for (const auto& each : answer.value()["objects"].asList()) {
        if (each["name"].asText() == "Lamp") {
            return std::string(each["id"].asText());
        }
    }

    return Error{"notFound", "Lamp", "The sample's scene has no object called Lamp.", "", ""};
}


// Sets the lamp's lumens and gives back the seq the hub gave the change.
static Result<uint64_t> light(const Address& address, const std::string& lamp, double lumens) {
    Json params = Json::Map{{"id", lamp}, {"path", "light.lumens"}, {"value", lumens}};
    Command command{"object.set", std::move(params), "bench"};

    auto answer = ask(address.port, address.token, command);
    if (!answer.ok()) {
        return answer.error();
    }

    return static_cast<uint64_t>(answer.value()["seq"].asInt());
}


// The seq in a line that says a tick took an edit in, or none for any other line.
static std::optional<uint64_t> echoed(const std::string& line) {
    auto read = parse(line);
    if (!read.ok() || !read.value().has("edit")) {
        return std::nullopt;
    }

    return static_cast<uint64_t>(read.value()["edit"].asInt());
}


// Whether the document the game printed at its end is of a whole run that took every edit.
static bool sound(const std::string& document) {
    auto read = parse(document);
    if (!read.ok() || read.value()["ticks"].asInt() != ticks) {
        return false;
    }

    const Json& run = read.value();
    if (!run["problems"].isList() || !run["problems"].asList().empty() || !run["events"].isList()) {
        return false;
    }

    // A refused edit is echoed like any other, and only this says the lamp didn't change.
    for (const auto& event : run["events"].asList()) {
        if (event["name"].asText() == "edit.refused") {
            return false;
        }
    }

    return true;
}


// The median and 99th percentile, in ms, from sending a change to hearing that a tick applied it.
Result<Figures> liveEdit() {
    // In this order, so that the game is stopped first, then the hub, and then the folder goes.
    Scratch scratch;
    auto copied = copy(scratch.folder);
    if (!copied.ok()) {
        return copied.error();
    }

    auto hub = serve(scratch.folder);
    if (!hub.ok()) {
        return hub.error();
    }

    const auto& address = hub.value().address;
    auto lamp = findLamp(address);
    if (!lamp.ok()) {
        return lamp.error();
    }

    auto started = platform::Program::start(std::filesystem::absolute(built / "orrery-run.exe"),
                                            {platform::spell(scratch.folder), std::string("scene=") + scene, "hub", "echo", "pace=real",
                                             "--maker", "bench", "ticks=" + std::to_string(ticks)});
    if (!started.ok()) {
        return started.error();
    }

    std::unique_ptr<platform::Program, End> game{new platform::Program(std::move(started.value()))};

    // Counts up from the lamp's 800, so that every send gives it a value it doesn't have.
    double lumens = 1000;
    std::string said;

    // The game says nothing when it has linked, and an edit sent before then is never echoed. So
    // untimed ones go until one comes back.
    double deadline = platform::now() + linkLimit;
    bool linked = false;

    while (!linked) {
        if (platform::now() >= deadline) {
            return Error{"busy", "orrery-run", "The game took no edit in.", "", said};
        }

        auto sent = light(address, lamp.value(), lumens++);
        if (!sent.ok()) {
            return sent.error();
        }

        if (auto line = game->line(linkPause)) {
            linked = echoed(*line).has_value();
            if (!linked) {
                said += *line + "\n";
            }
        } else if (game->wait(0)) {
            return Error{"invalid", "orrery-run", "The game ended before it took an edit in.", "", said};
        }
    }

    // Each seq, with when it was sent and when the game's line for it came.
    std::map<uint64_t, double> sends;
    std::map<uint64_t, double> echoes;
    {
        // The echo can come before the hub's answer does, so another thread takes the lines.
        std::jthread listener([&] {
            while (auto line = game->line(quietLimit)) {
                double came = platform::now();

                if (auto seq = echoed(*line)) {
                    echoes.emplace(*seq, came);
                } else {
                    said += *line + "\n";
                }
            }
        });

        double first = platform::now();

        for (int each = 0; each < edits; each++) {
            // Timed from the first send, as timing from the last would add each sleep's lateness.
            std::chrono::duration<double> pause(first + each * gap - platform::now());
            std::this_thread::sleep_for(pause);

            double sending = platform::now();
            auto seq = light(address, lamp.value(), lumens++);
            if (!seq.ok()) {
                return seq.error();
            }

            sends.emplace(seq.value(), sending);
        }
    }

    if (game->wait(exitLimit) != 0 || !sound(said)) {
        return Error{"invalid", "orrery-run", "The game didn't run to its end with every edit.", "", said};
    }

    std::vector<double> times;
    for (const auto& [seq, sending] : sends) {
        auto echo = echoes.find(seq);
        if (echo == echoes.end()) {
            return Error{"notFound", "seq", "The game never echoed an edit.", "", std::to_string(seq)};
        }

        times.push_back((echo->second - sending) * 1000);
    }

    return Figures{{"median", median(times)}, {"p99", percentile(times, 99)}};
}

} // namespace orrery::bench
