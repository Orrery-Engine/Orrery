// Matching by whole words first and then by the starts of words.
#include "ui/match.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace orrery::ui {

using match::Fit;
using match::Rank;


// The text with A to Z made small. The editor's rules have the same in editor/letters.h, which this
// library can't include, since what draws doesn't link the rules.
static std::string lowered(std::string text) {
    std::ranges::for_each(text, [](char& letter) {
        if (letter >= 'A' && letter <= 'Z') {
            letter = static_cast<char>(letter - 'A' + 'a');
        }
    });

    return text;
}


// Small letters, with the marks between words turned into spaces.
static std::string plain(const std::string& text) {
    std::string words = lowered(text);
    std::ranges::replace_if(words, [](char letter) { return letter == '-' || letter == '.' || letter == '_'; }, ' ');

    return words;
}


// Where the rest of what was typed lies, split over the starts of words from this byte on. The
// longest piece at the first word is tried first.
static std::optional<std::vector<int>> split(const std::string& name, const std::vector<size_t>& starts, size_t from,
                                             std::string_view rest) {
    if (rest.empty()) {
        return std::vector<int>{};
    }

    for (size_t start : starts) {
        if (start < from) {
            continue;
        }

        size_t length = 0;
        while (length < rest.size() && start + length < name.size() && name[start + length] == rest[length]) {
            length++;
        }

        for (; length > 0; length--) {
            auto after = split(name, starts, start + length, rest.substr(length));
            if (!after) {
                continue;
            }

            std::vector<int> places;
            for (size_t index = 0; index < length; index++) {
                places.push_back(int(start + index));
            }
            places.insert(places.end(), after->begin(), after->end());
            return places;
        }
    }

    return std::nullopt;
}


std::string match::trimmed(const std::string& typed) {
    size_t first = typed.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "";
    }

    return lowered(typed.substr(first, typed.find_last_not_of(' ') + 1 - first));
}


std::optional<Fit> match::fit(const std::string& name, const std::string& typed) {
    std::string words = plain(name);
    std::string letters = plain(typed);

    std::vector<size_t> starts;
    for (size_t index = 0; index < words.size(); index++) {
        if (index == 0 || words[index - 1] == ' ') {
            starts.push_back(index);
        }
    }

    auto begins = [&](size_t start) { return words.compare(start, letters.size(), letters) == 0; };
    auto word = std::ranges::find_if(starts, begins);
    size_t whole = word != starts.end() ? *word : words.find(letters);

    if (whole != std::string::npos) {
        Fit found{Rank::inside, {}};
        if (words == letters) {
            found.rank = Rank::exact;
        } else if (whole == 0) {
            found.rank = Rank::start;
        } else if (word != starts.end()) {
            found.rank = Rank::word;
        }

        for (size_t index = 0; index < letters.size(); index++) {
            found.places.push_back(int(whole + index));
        }
        return found;
    }

    std::erase(letters, ' ');
    auto places = split(words, starts, 0, letters);
    return places ? std::optional(Fit{Rank::split, *places}) : std::nullopt;
}


std::vector<int> match::holding(const std::vector<std::string>& names, const std::string& typed) {
    std::vector<int> found;

    for (size_t index = 0; index < names.size(); index++) {
        if (names[index].find(typed) != std::string::npos) {
            found.push_back(int(index));
        }
    }

    return found;
}

} // namespace orrery::ui
