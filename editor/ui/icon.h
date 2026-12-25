// Phosphor's icons, each drawn at the exact size it has on the screen.
#pragma once

#include "ui/draw.h"

#include <imgui.h>

#include <string_view>

namespace orrery::ui::icon {

// Filled is for what's selected or switched on.
enum class Weight { regular, filled };


// Draws an icon by Phosphor's name for it, with its top left corner at x and y, in the page's
// pixels. The corner lands on a whole pixel of the screen, as it does in a browser. Throws
// std::invalid_argument when there's no such icon in that weight.
void draw(
    const Pen& pen,
    std::string_view name,
    float x,
    float y,
    float size,
    ImU32 colour,
    Weight weight = Weight::regular
);

} // namespace orrery::ui::icon
