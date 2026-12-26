// What the sample's command box offers, and which of it fits what somebody has typed. It draws
// nothing.
#pragma once

#include <string>
#include <vector>

namespace orrery::ui::sample {

// One thing that can be chosen.
struct Offer {
    const char* icon;
    const char* name;
    const char* about = "";
    const char* worth = ""; // what it is now, or the key for it
    bool key = false;       // whether worth is a key
    bool on = false;
};


// An offer that fits, with the letters that matched in its name and in what's said about it, as
// bytes. There are none of either before anything is typed.
struct Found {
    const Offer* offer;
    int rank = 0; // lower for a better match
    std::vector<int> places;
    std::vector<int> aboutPlaces;
};


// A group's name and the row it starts at.
struct Group {
    const char* name;
    int row;
};


struct Answers {
    std::vector<Found> found;
    std::vector<Group> groups;
};

// Everything there is, in its groups, or once something's typed the offers that fit it, best first
// and with no groups.
Answers answers(const std::string& words);

} // namespace orrery::ui::sample
