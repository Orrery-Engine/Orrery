// The offers are some of the prototype's, and the rules are sift's in prototypes/editor/offers.js.
#include "ui/sample/offers.h"

#include "ui/match.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

namespace orrery::ui {

using sample::Answers;
using sample::Found;
using sample::Offer;

// The fewest letters that are looked for in what's said about an offer.
constexpr size_t enough = 3;


struct Section {
    const char* name;
    std::span<const Offer> offers;
};


constexpr Offer lamp[] = {
    {"crosshair", "Focus on Lamp", "", "F", true},
    {"eye-slash", "Hide Lamp"},
};

constexpr Offer last[] = {{"play", "Play", "Run the game in the whole window"}};

constexpr Offer editor[] = {
    {"grid-nine", "Grid", "Lines on the floor", "Off"}, {"magnet", "Snap while dragging", "", "On", false, true},
    {"cursor", "Select tool", "", "Q", true},           {"arrows-out-cardinal", "Move tool", "", "W", true, true},
    {"arrows-clockwise", "Rotate tool", "", "E", true}, {"arrows-out-simple", "Scale tool", "", "R", true},
};

constexpr Section sections[] = {{"Lamp", lamp}, {"Last run", last}, {"Editor", editor}};


// Everything, in its groups.
static Answers everything() {
    Answers made;

    for (const Section& section : sections) {
        made.groups.push_back({section.name, int(made.found.size())});
        for (const Offer& each : section.offers) {
            made.found.push_back({.offer = &each});
        }
    }

    return made;
}


// How an offer fits what's typed, if it does. What's said about it counts for less than its name.
static std::optional<Found> fitted(const Offer& offer, const std::string& typed) {
    if (auto fit = match::fit(offer.name, typed)) {
        return Found{.offer = &offer, .rank = int(fit->rank), .places = fit->places};
    }
    if (typed.size() < enough) {
        return std::nullopt;
    }

    auto about = match::fit(offer.about, typed);
    if (!about || about->rank >= match::Rank::inside) {
        return std::nullopt;
    }
    return Found{.offer = &offer, .rank = int(match::Rank::split) + 1, .aboutPlaces = about->places};
}


Answers sample::answers(const std::string& words) {
    std::string typed = match::trimmed(words);
    if (typed.empty()) {
        return everything();
    }

    Answers made;
    for (const Section& section : sections) {
        for (const Offer& each : section.offers) {
            if (auto found = fitted(each, typed)) {
                made.found.push_back(*found);
            }
        }
    }

    std::ranges::stable_sort(made.found, {}, &Found::rank);
    return made;
}

} // namespace orrery::ui
