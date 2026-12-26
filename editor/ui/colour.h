// A light's colour as a person picks it and types it: by hue, strength and brightness, and as six
// figures. It's arithmetic, with no drawing in it.
#pragma once

#include <array>
#include <optional>
#include <string>

namespace orrery::ui {

// Red, green and blue from 0 to 1, as a light's colour is stored.
using Colour = std::array<double, 3>;


// The same colour as the picker lays it out.
struct Tint {
    double hue = 0;      // degrees round from red, up to the red at 360
    double strength = 0; // 0 for a grey, 1 for as strong as it goes
    double bright = 0;   // 0 for black
};


namespace colour {

// A colour's tint, with what the colour can't say taken from the last one. A grey has no hue and
// black has no strength either, and somebody dragging through them expects both back. A last one
// that already makes this colour stands as it is, as the red at 360 would otherwise turn into the
// red at 0.
Tint tint(const Colour& colour, const Tint& last = {});


// The colour that a tint makes.
Colour mixed(const Tint& tint);


// A colour as six capital figures, such as FFB866.
std::string hex(const Colour& colour);


// The colour that somebody typed, or none when the text isn't one. It's six figures in any case,
// with or without a # ahead of them and spaces round it all. Three figures are none.
std::optional<Colour> read(std::string words);

} // namespace colour

} // namespace orrery::ui
