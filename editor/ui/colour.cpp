// A light's colour as a person picks it and types it.
#include "ui/colour.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <system_error>

namespace orrery::ui {

// Degrees in the whole circle of hues, and between two of its six corners, which are red, yellow,
// green, cyan, blue and magenta.
constexpr double circle = 360;
constexpr double corner = 60;
constexpr double corners = 6;

// The most that one of red, green and blue is when it's written, and how many figures that takes.
constexpr double most = 255;
constexpr size_t pair = 2;
constexpr int sixteens = 16;


Tint colour::tint(const Colour& colour, const Tint& last) {
    if (mixed(last) == colour) {
        return last;
    }

    auto [red, green, blue] = colour;
    double bright = std::max({red, green, blue});
    double spread = bright - std::min({red, green, blue});

    if (bright <= 0) {
        return {last.hue, last.strength, 0};
    }
    if (spread <= 0) {
        return {last.hue, 0, bright};
    }

    // How many corners round from red, counted from the nearest of red, green and blue.
    double round = 0;
    if (bright == red) {
        round = (green - blue) / spread;
    } else if (bright == green) {
        round = (blue - red) / spread + 2;
    } else {
        round = (red - green) / spread + 4;
    }

    double hue = round * corner;
    return {hue < 0 ? hue + circle : hue, spread / bright, bright};
}


Colour colour::mixed(const Tint& tint) {
    // Each of the three is full for two corners, falls over the next, is out for two and comes back.
    // They do the same thing, starting this many corners apart.
    auto part = [&](double shift) {
        double place = std::fmod(shift + tint.hue / corner, corners);
        double lost = std::clamp(std::min(place, 4 - place), 0.0, 1.0);

        return tint.bright - tint.bright * tint.strength * lost;
    };

    return {part(5), part(3), part(1)};
}


std::string colour::hex(const Colour& colour) {
    std::string words;
    for (double part : colour) {
        words += std::format("{:02X}", std::lround(part * most));
    }

    return words;
}


std::optional<Colour> colour::read(std::string words) {
    words.erase(0, words.find_first_not_of(' '));
    words.erase(words.find_last_not_of(' ') + 1);
    if (words.starts_with('#')) {
        words.erase(0, 1);
    }

    Colour colour{};
    if (words.size() != colour.size() * pair) {
        return std::nullopt;
    }

    for (size_t index = 0; index < colour.size(); index++) {
        // Unsigned, as a minus sign would be read otherwise.
        unsigned value = 0;
        const char* start = words.data() + index * pair;
        auto parsed = std::from_chars(start, start + pair, value, sixteens);

        if (parsed.ec != std::errc() || parsed.ptr != start + pair) {
            return std::nullopt;
        }

        colour[index] = value / most;
    }

    return colour;
}

} // namespace orrery::ui
