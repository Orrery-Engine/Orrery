#include "sim/replay.h"

#include "core/hash.h"
#include "core/json.h"

#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <limits>

namespace orrery {

static Error invalid(std::string path, std::string want) {
    return {"invalid", std::move(path), "A value is missing or isn't what goes there.", std::move(want), ""};
}

static Error mismatch(std::string path, std::string want) {
    return {"mismatch", std::move(path), "That isn't the kind of value that goes here.", std::move(want), ""};
}

// A map with no key but these. path is empty for the whole file.
static Result<Ok> keyed(const Json& value, const std::string& path, std::initializer_list<std::string_view> keys) {
    if (!value.isMap()) return mismatch(path, "a map");
    for (const auto& [key, held] : value.asMap())
        if (std::ranges::find(keys, key) == keys.end())
            return Error{"unknown", path.empty() ? key : path + "." + key, "A replay has no key by that name. Take it out.", "", ""};
    return Ok{};
}

// What a key holds, which has to be there and be of one kind.
static Result<Json> need(const Json& map, const std::string& path, const std::string& key, bool (Json::*is)() const, const char* want) {
    auto place = path.empty() ? key : path + "." + key;
    if (!map.has(key)) return invalid(place, want);
    if (!(map[key].*is)()) return mismatch(place, want);
    return map[key];
}

// A world's hash under a key. Gives back its 16 hex digits.
static Result<std::string> digits(const Json& file, const std::string& key) {
    auto held = need(file, "", key, &Json::isText, "16 hex digits");
    if (!held.ok()) {
        return held.error();
    }

    const auto& text = held.value().asText();
    if (text.size() != 16 || text.find_first_not_of("0123456789abcdef") != std::string::npos) {
        return invalid(key, "16 hex digits in lower case");
    }

    return text;
}

static Result<Frame> readFrame(const Json& value, const std::string& path) {
    auto shaped = keyed(value, path, {"edits", "press"});
    if (!shaped.ok()) return shaped.error();
    Frame frame;

    if (value.has("press")) {
        auto press = need(value, path, "press", &Json::isMap, "a map from actions to numbers");
        if (!press.ok()) return press.error();
        for (const auto& [action, held] : press.value().asMap()) {
            if (!held.isNumber()) return mismatch(path + ".press." + action, "a number");
            frame.press[action] = held.asNumber();
        }
    }

    if (value.has("edits")) {
        auto edits = need(value, path, "edits", &Json::isList, "a list of commands");
        if (!edits.ok()) return edits.error();
        for (const auto& entry : edits.value().asList()) {
            auto place = path + ".edits." + std::to_string(frame.edits.size());
            auto command = keyed(entry, place, {"maker", "method", "params"});
            if (!command.ok()) return command.error();
            auto method = need(entry, place, "method", &Json::isText, "text");
            if (!method.ok()) return method.error();
            auto maker = need(entry, place, "maker", &Json::isText, "text");
            if (!maker.ok()) return maker.error();
            frame.edits.push_back({method.value().asText(), entry["params"], maker.value().asText()});
        }
    }
    return frame;
}

Result<Replay> readReplay(std::string_view text) {
    auto parsed = parse(text);
    if (!parsed.ok()) return parsed.error();
    const auto& file = parsed.value();
    auto shaped = keyed(file, "", {"frames", "hash", "scene", "seed", "start", "tickRate", "ticks"});
    if (!shaped.ok()) return shaped.error();
    Replay replay;

    auto scene = need(file, "", "scene", &Json::isText, "a scene ID");
    if (!scene.ok()) return scene.error();
    auto id = Id::parse(scene.value().asText());
    if (!id.ok() || id.value().kind() != Id::Kind::scene) return invalid("scene", "a scene ID");
    replay.scene = id.value();

    // The file holds a signed number, so the upper half of the seeds are written as negative ones.
    auto seed = need(file, "", "seed", &Json::isInt, "a whole number");
    if (!seed.ok()) return seed.error();
    replay.seed = static_cast<uint64_t>(seed.value().asInt());

    // Never guessed, as a recording without one could have been made at any rate.
    if (!file.has("tickRate")) {
        return Error{"invalid", "tickRate", "The recording was made before recordings kept their tick rate. Record the run again.",
                     "a whole number", ""};
    }
    auto tickRate = need(file, "", "tickRate", &Json::isInt, "a whole number");
    if (!tickRate.ok()) return tickRate.error();
    const auto rate = tickRate.value().asInt();
    if (rate < 1 || rate > std::numeric_limits<int>::max()) {
        auto want = "1 to " + std::to_string(std::numeric_limits<int>::max());
        return Error{"range", "tickRate", "No run can tick at that rate. Record the run again.", want, std::to_string(rate)};
    }
    replay.tickRate = static_cast<int>(rate);

    auto ticks = need(file, "", "ticks", &Json::isInt, "a whole number");
    if (!ticks.ok()) return ticks.error();
    if (ticks.value().asInt() < 0) return Error{"range", "ticks", "A run can't be shorter than nothing.", "at least 0", ""};
    replay.ticks = static_cast<uint64_t>(ticks.value().asInt());

    auto hash = digits(file, "hash");
    if (!hash.ok()) return hash.error();
    replay.hash = hash.value();

    auto start = digits(file, "start");
    if (!start.ok()) return start.error();
    replay.start = start.value();

    auto frames = need(file, "", "frames", &Json::isMap, "a map from ticks to frames");
    if (!frames.ok()) return frames.error();
    for (const auto& [key, value] : frames.value().asMap()) {
        auto path = "frames." + key;
        // One way to write each tick, so that two keys can't mean the same one.
        bool plain = !key.empty() && key.find_first_not_of("0123456789") == std::string::npos && (key == "0" || key[0] != '0');
        if (!plain) return invalid(path, "a tick in plain digits");

        uint64_t tick = 0;
        auto read = std::from_chars(key.data(), key.data() + key.size(), tick);
        if (read.ec != std::errc() || tick >= replay.ticks)
            return Error{"range", path, "The run ends before this tick, so it would never play.", "below ticks", ""};

        auto frame = readFrame(value, path);
        if (!frame.ok()) return frame.error();
        replay.frames[tick] = std::move(frame.value());
    }
    return replay;
}

Result<std::string> writeReplay(const Replay& replay) {
    Json file;
    file["scene"] = replay.scene.text();
    file["seed"] = replay.seed;
    // Written at 60 too, so that a file with no rate can only be an old one.
    file["tickRate"] = replay.tickRate;
    file["ticks"] = replay.ticks;
    file["hash"] = replay.hash;
    file["start"] = replay.start;
    auto& frames = file["frames"] = Json::Map();

    for (const auto& [tick, frame] : replay.frames) {
        Json entry = Json::Map();
        for (const auto& [action, value] : frame.press) entry["press"][action] = value;
        // A list, though our files keep collections as maps: the order of edits matters, and nobody merges a replay.
        Json::List edits;
        for (const auto& command : frame.edits)
            edits.push_back(Json::Map{{"maker", command.maker}, {"method", command.method}, {"params", command.params}});
        if (!edits.empty()) entry["edits"] = std::move(edits);
        frames[std::to_string(tick)] = std::move(entry);
    }

    auto text = write(file);
    if (text.size() > textLimit) {
        return Error{"invalid", "frames", "The recording is too long to be played back. Run fewer ticks.",
                     "at most " + std::to_string(textLimit) + " bytes", std::to_string(text.size()) + " bytes"};
    }
    return text;
}

Result<uint64_t> play(Sim& sim, const Replay& replay) {
    // Before the first tick. Over another level the run ends in another hash with no reason given.
    auto over = hex(hash(sim.world()));
    if (over != replay.start) {
        return Error{"stale", "start", "The level has changed since the recording was made. Record the run again.", replay.start, over};
    }

    while (sim.tick() < replay.ticks) {
        if (auto found = replay.frames.find(sim.tick()); found != replay.frames.end()) {
            for (const auto& [action, value] : found->second.press) sim.press(action, value);
            for (const auto& command : found->second.edits) sim.edit(command);
        }
        sim.step();
    }
    return sim.hash();
}

} // namespace orrery
