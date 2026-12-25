#include "core/id.h"

namespace orrery {

// The kind letters, in the order of Id::Kind.
constexpr std::string_view letters = "espa";
// Crockford's base32 alphabet in lower case. Each character holds 5 bits, so 12 of them hold the 60 random ones.
constexpr std::string_view digits = "0123456789abcdefghjkmnpqrstvwxyz";

Id Id::make(Kind kind, Random& random) {
    // Two statements, because C++ leaves open which of two calls in one expression runs first.
    uint64_t high = random.next();
    uint64_t low = random.next();
    uint64_t number = (high << 32 | low) >> 4;
    return {static_cast<uint64_t>(kind) << 60 | number};
}

Result<Id> Id::parse(std::string_view text) {
    auto refuse = [&] {
        return Error{"invalid", "", "That isn't an ID.", "e_, s_, p_ or a_ and 12 characters from " + std::string(digits),
                     std::string(text)};
    };
    if (text.size() != 14 || text[1] != '_') return refuse();
    auto kind = letters.find(text[0]);
    if (kind == std::string_view::npos) return refuse();

    uint64_t number = 0;
    for (char character : text.substr(2)) {
        auto digit = digits.find(character);
        if (digit == std::string_view::npos) return refuse();
        number = number << 5 | digit;
    }

    // e_ and twelve zeros spells the empty ID, which no file may name.
    Id id{kind << 60 | number};
    if (!id) return refuse();
    return id;
}

std::string Id::text() const {
    std::string written{letters[bits >> 60], '_'};
    // Highest bits first, so that IDs of one kind sort the same as text and as numbers.
    for (int shift = 55; shift >= 0; shift -= 5) written += digits[bits >> shift & 31];
    return written;
}

} // namespace orrery

// A line for timing CI. It never merges.
