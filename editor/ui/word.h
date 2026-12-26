// Finding a word in some text, for a double click. It's arithmetic on the bytes of UTF-8.
#pragma once

#include <string>

namespace orrery::ui {

// A run of letters, by the bytes it starts at and stops before.
struct Span {
    int from = 0, to = 0;

    bool operator==(const Span&) const = default;
};


namespace word {

// The byte that the letter before this one starts at, or 0 when there's none before it.
int before(const std::string& words, int byte);


// The word that has the letter starting at this byte, as Chrome takes it: letters and figures
// together, with a point between two figures, and any other mark by itself. Past the end it's the
// last word.
Span around(const std::string& words, int byte);

} // namespace word

} // namespace orrery::ui
