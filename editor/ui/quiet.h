// The bar that says Windows has animations turned off, and offers to have movement here all the same.
#pragma once

#include "ui/draw.h"

#include <optional>

namespace orrery::ui::quiet {

// Draws the bar low in the view, and no lower than a window this tall. Gives back what a press on it
// chose, if there was one: true to show movement and false to keep still.
std::optional<bool> draw(const Pen& pen, const Box& view, float height);

} // namespace orrery::ui::quiet
