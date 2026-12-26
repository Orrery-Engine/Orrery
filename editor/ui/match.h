// Whether what somebody typed is in a name, and how well it fits. It's the command box's rule, from
// prototypes/editor/offers.js, and draws nothing.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace orrery::ui::match {

// How a name fits what was typed, from the best down: it's all of the name, it starts it, it starts
// a word in it, it's anywhere inside, or it's split over the starts of a few words.
enum class Rank { exact, start, word, inside, split };


struct Fit {
    Rank rank;
    std::vector<int> places; // the bytes of the name that matched
};


// What was typed with the spaces round it gone and its letters made small, which is how the two
// below want it.
std::string trimmed(const std::string& typed);


// How a name fits what was typed, or none when it doesn't. Dots, dashes and underscores count as
// spaces, and "fol" finds Focus on Lamp.
std::optional<Fit> fit(const std::string& name, const std::string& typed);


// The numbers of the names that have this in them, in their order. The names have to be small
// letters already, as making ten thousand small at each key would take longer than looking.
std::vector<int> holding(const std::vector<std::string>& names, const std::string& typed);

} // namespace orrery::ui::match
