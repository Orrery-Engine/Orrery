// A switch that's on or off.
#pragma once

#include "ui/controls/control.h"

#include <optional>

namespace orrery::ui::toggle {

// Its size, in the page's pixels.
inline constexpr float width = 36;
inline constexpr float height = 20;


// Where the knob sits, from 0 for off to 1 for on. It can be between the two, on its way.
Box knob(const Box& box, float along);


// Draws the switch with its top left corner here, and gives back what a press turned it to, if
// there was one.
std::optional<bool> draw(const Pen& pen, const char* name, float x, float y, bool on);

} // namespace orrery::ui::toggle
