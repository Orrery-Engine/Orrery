// orrery capture: asks orrery-run for a picture in the runner's own words, and puts its answer back
// into the words somebody typed.

#include "capture.h"

#include "core/json.h"
#include "core/platform.h"
#include "hub/workspace.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string_view>
#include <system_error>
#include <vector>

namespace orrery::capture {

// The params that have to be typed. tick is the one other that's taken.
constexpr std::array<std::string_view, 4> needed{"scene", "camera", "size", "out"};

// In s, how long each wait for the runner is before the lines it has printed are taken.
constexpr double glance = 0.01;


// What orrery-run is started with, or what's wrong with the params.
static Result<std::vector<std::string>> arguments(const std::filesystem::path& workspace, const std::map<std::string, std::string>& words,
                                                  const std::string& maker) {
    for (const auto& [name, word] : words) {
        if (name != "tick" && std::ranges::find(needed, name) == needed.end()) {
            return Error{"unknown", name, "capture has no param by that name. Take it out.", "", ""};
        }
    }

    for (std::string_view name : needed) {
        if (!words.contains(std::string(name))) {
            return Error{"invalid", std::string(name), "capture needs scene, camera, size and out. Add this one.", "", ""};
        }
    }

    // out is from the folder the person is in. An empty one is left for the runner to refuse.
    std::string out = words.at("out");
    if (!out.empty()) {
        std::error_code failed;
        out = platform::spell(std::filesystem::absolute(out, failed));
    }

    // With no tick it's the level as it stands.
    const std::string ticks = words.contains("tick") ? words.at("tick") : "0";

    std::vector<std::string> asked{platform::spell(workspace),
                                   "scene=" + words.at("scene"),
                                   "camera=" + words.at("camera"),
                                   "size=" + words.at("size"),
                                   "capture=" + out,
                                   "ticks=" + ticks};

    // A running hub holds the level. The runner reads its token for itself.
    auto hub = Address::read(workspace);
    if (hub.ok() && platform::alive(hub.value().pid)) {
        asked.insert(asked.end(), {"hub", "frozen", "--maker", maker});
    }

    return asked;
}


// The Error orrery-run printed, under the names typed here, or one of ours when what it printed
// isn't an Error.
static Error complaint(const std::string& printed) {
    const auto parsed = parse(printed);
    if (!parsed.ok() || !parsed.value()["code"].isText()) {
        return {"invalid", "orrery-run",
                "orrery-run failed without saying why. Run it again, and if it fails the same way, "
                "build it again.",
                "", printed};
    }

    const Json& said = parsed.value();
    Error error{said["code"].asText(), said["path"].asText(), said["detail"].asText(), said["want"].asText(), said["got"].asText()};

    // The runner's names for what was typed as out and tick.
    if (error.path == "capture") {
        error.path = "out";
    }
    if (error.path == "ticks") {
        error.path = "tick";
    }

    return error;
}


int run(const std::filesystem::path& workspace, const std::map<std::string, std::string>& words, const std::string& maker,
        int (*refuse)(const Error&)) {
    auto asked = arguments(workspace, words, maker);
    if (!asked.ok()) {
        return refuse(asked.error());
    }

    // It isn't left, so whoever stops orrery stops the runner too.
    const auto program = platform::executable().parent_path() / "orrery-run.exe";
    auto runner = platform::Program::start(program, asked.value());
    if (!runner.ok()) {
        return refuse(runner.error());
    }

    std::string printed;
    std::optional<int> exit;
    while (!exit) {
        // Asked before the lines are taken, so that the last round takes all that are left.
        exit = runner.value().wait(glance);
        while (auto line = runner.value().line(0)) {
            printed += *line + "\n";
        }
    }

    // Its errors come in the same lines as its document, so the exit code says which this is.
    if (*exit == 0) {
        std::fputs(printed.c_str(), stdout);
        return 0;
    }

    refuse(complaint(printed));
    return *exit;
}

} // namespace orrery::capture
