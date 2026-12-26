// Follows a running hub.

#include "follow.h"

#include "command/command.h"
#include "core/platform.h"
#include "link/ask.h"

#include <algorithm>
#include <utility>

namespace orrery::runner {

// Picks what a hub's status lists for this scene's objects. Gives back those, as the hub worded them.
static std::vector<Problem> under(const Json& status, Id scene) {
    // The folder itself is listed when it can't be opened.
    const auto folder = "scenes/" + scene.text() + "/objects";
    std::vector<Problem> found;

    for (const auto& each : status["problems"].asList()) {
        const auto& file = each["file"].asText();
        if (file == folder || file.starts_with(folder + "/")) {
            const auto line = static_cast<int>(each["line"].asInt());
            found.push_back({file, line, each["code"].asText(), each["path"].asText(), each["detail"].asText()});
        }
    }

    return found;
}


Result<Joined> find(const std::filesystem::path& workspace, const std::string& maker, const std::string& scene) {
    auto address = Address::read(workspace);
    if (!address.ok()) {
        return address.error();
    }

    if (!platform::alive(address.value().pid)) {
        return Error{"notFound", "hub", "The hub that was here has stopped. Start one, or leave hub out.", "", ""};
    }

    // Asked before the scene is read. An object mended between the two calls would otherwise be missing from the run with
    // nothing listed, where this way round the worst is one listed that has since been mended.
    auto status = ask(address.value().port, address.value().token, {"status", Json::Map(), maker});
    if (!status.ok()) {
        return status.error();
    }

    auto read = start(address.value().port, address.value().token, maker, scene);
    if (!read.ok()) {
        return read.error();
    }

    auto problems = under(status.value(), read.value().scene);
    return Joined{address.value(), std::move(read.value()), std::move(problems)};
}


std::optional<Error> ended(const Result<std::vector<Change>>& taken, Id scene) {
    if (!taken.ok()) {
        return taken.error();
    }

    // The whole batch is looked through before any of it is fed. A recording that stops here would
    // otherwise hold edits at a tick it never reached, and couldn't be read back.
    auto restarts = [&](const Change& change) { return reach(change, scene) == Reach::restart; };
    if (std::ranges::any_of(taken.value(), restarts)) {
        return Error{"conflict", "record", "A prefab was made or placed, and a recording can't take that in. It stops here.", "", ""};
    }

    return {};
}


std::vector<uint64_t> feed(Game& game, std::vector<Change> changes) {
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

} // namespace orrery::runner
