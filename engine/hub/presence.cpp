// Who holds a name, what's listed at a time, and reading what a maker says of itself.
#include "hub/presence.h"

#include <algorithm>
#include <utility>

namespace orrery {

// Objects kept in a trail.
constexpr size_t trailLimit = 8;
// Objects in a selection.
constexpr size_t selectionLimit = 256;
// Characters in a saying, so that it fits beside a marker.
constexpr size_t sayingLimit = 120;


// The first of maker, maker 2, maker 3 and so on that no editor holds and no agent works under.
std::string Presence::join(const std::string& maker, double now) {
    auto taken = [&](const std::string& name) {
        const auto found = makers.find(name);
        if (found == makers.end()) {
            return false;
        }

        const Maker& other = found->second;
        const bool held = now - other.held <= cameraLife;

        // Somebody heard from this long after a camera last held the name has no camera, which is an
        // agent. An editor tells its camera every second, so one that closed was last heard close to it.
        const bool working = now - other.heard <= markerLife && other.heard - other.held > cameraLife;

        return held || working;
    };

    std::string name = maker;
    for (int number = 2; taken(name); number++) {
        name = maker + " " + std::to_string(number);
    }

    // Somebody of that name may have closed a moment ago and still be listed. What they said and where
    // they were isn't true of the one who just opened.
    Maker& joined = heard(name, now);
    joined = Maker{.slot = joined.slot, .heard = now, .held = now};

    return name;
}


// Keeps what an editor just told. A tell with no camera holds no name.
void Presence::tell(const std::string& maker, Id scene, Json camera, std::vector<Id> selection, double now) {
    Maker& teller = heard(maker, now);

    if (!camera.isNull()) {
        teller.held = now;
        teller.aimed = now;
    }

    teller.scene = scene;
    teller.camera = std::move(camera);
    teller.selection = std::move(selection);
}


// Keeps what a maker says it's doing.
void Presence::say(const std::string& maker, std::string text, double now) { heard(maker, now).saying = std::move(text); }


// Puts an object at the front of the maker's trail, which holds each object once.
void Presence::touched(const std::string& maker, Id scene, Id object, double now) {
    Maker& toucher = heard(maker, now);
    toucher.scene = scene;

    std::erase(toucher.trail, object);
    toucher.trail.insert(toucher.trail.begin(), object);

    if (toucher.trail.size() > trailLimit) {
        toucher.trail.pop_back();
    }
}


// Everybody heard from in the last markerLife, without the cameras that have gone quiet.
std::vector<Sighting> Presence::list(double now) const {
    std::vector<Sighting> sightings;

    for (const auto& [name, maker] : makers) {
        const double age = now - maker.heard;
        if (age > markerLife) {
            continue;
        }

        const Json camera = now - maker.aimed <= cameraLife ? maker.camera : Json();

        sightings.push_back({name, maker.slot, maker.scene, camera, maker.selection, maker.trail, maker.saying, age});
    }

    return sightings;
}


// The maker by that name, made if presence hasn't heard of them.
Presence::Maker& Presence::heard(const std::string& name, double now) {
    const auto [found, met] = makers.try_emplace(name);
    Maker& maker = found->second;

    if (met) {
        maker.slot = static_cast<int>(makers.size()) - 1;
    } else if (now - maker.heard > markerLife) {
        maker = Maker{.slot = maker.slot};
    }

    maker.heard = now;
    return maker;
}


// A camera is exactly centre, a list of three numbers, and distance, turn, tilt and angle.
Result<Json> readCamera(const Json& given) {
    const auto& centre = given["centre"];
    bool whole = given.asMap().size() == 5 && centre.asList().size() == 3 && std::ranges::all_of(centre.asList(), &Json::isNumber);

    for (const char* part : {"distance", "turn", "tilt", "angle"}) {
        whole = whole && given[part].isNumber();
    }

    if (!whole) {
        return Error{"mismatch", "camera", "A camera is centre, distance, turn, tilt and angle, and nothing else.",
                     "a centre of three numbers, and a number for each of the other four", ""};
    }

    return given;
}


// The objects an editor has selected, whether or not they still exist.
Result<std::vector<Id>> readSelection(const Json& given) {
    if (!given.isList()) {
        return Error{"mismatch", "selection", "That isn't the kind of value that goes here.", "a list of object IDs", ""};
    }

    const size_t count = given.asList().size();
    if (count > selectionLimit) {
        return Error{"range", "selection", "That's more objects than a selection can show.", "at most " + std::to_string(selectionLimit),
                     std::to_string(count)};
    }

    std::vector<Id> selection;

    for (const auto& each : given.asList()) {
        const auto id = Id::parse(each.asText());
        if (!id.ok() || id.value().kind() != Id::Kind::object) {
            return Error{"invalid", "selection", "A selection holds object IDs and nothing else.", "an object's ID", each.asText()};
        }

        selection.push_back(id.value());
    }

    return selection;
}


// What a maker says it's doing. Its length is counted in characters, so no language gets fewer.
Result<std::string> readSaying(const Json& given) {
    if (!given.isText()) {
        return Error{"invalid", "text", "A param is missing or isn't what goes there.", "text", ""};
    }

    // Every byte of UTF-8 starts a character, apart from those that begin with the bits 10.
    const auto starts = [](char byte) { return (byte & 0xC0) != 0x80; };
    const auto length = static_cast<size_t>(std::ranges::count_if(given.asText(), starts));

    if (length > sayingLimit) {
        return Error{"range", "text", "That's too long to show beside a marker. Say it shorter.",
                     "at most " + std::to_string(sayingLimit) + " characters", std::to_string(length)};
    }

    return given.asText();
}


// What's empty is left out of a maker's map.
Json listed(const std::vector<Sighting>& sightings) {
    auto spelled = [](const std::vector<Id>& ids) {
        Json::List texts;
        for (const Id id : ids) {
            texts.push_back(id.text());
        }

        return texts;
    };

    Json::Map makers;

    for (const auto& sighting : sightings) {
        Json::Map maker{{"slot", sighting.slot}, {"age", sighting.age}};

        if (sighting.scene) {
            maker["scene"] = sighting.scene.text();
        }
        if (!sighting.camera.isNull()) {
            maker["camera"] = sighting.camera;
        }
        if (!sighting.selection.empty()) {
            maker["selection"] = spelled(sighting.selection);
        }
        if (!sighting.trail.empty()) {
            maker["trail"] = spelled(sighting.trail);
        }
        if (!sighting.saying.empty()) {
            maker["saying"] = sighting.saying;
        }

        makers.emplace(sighting.maker, std::move(maker));
    }

    return makers;
}

} // namespace orrery
