// A colour as six figures in a field that can be typed over.
#pragma once

#include "ui/colour.h"
#include "ui/controls/control.h"

#include <optional>

namespace orrery::ui::hex {

// Draws the field, with a # at its left and the figures after it. Gives back the colour that was
// typed, once somebody has finished and if its figures are new ones. Anything that isn't a colour
// gives back none, and the old one is shown again.
std::optional<Colour> draw(const Pen& pen, const char* name, const Box& box, const Colour& value);

} // namespace orrery::ui::hex
