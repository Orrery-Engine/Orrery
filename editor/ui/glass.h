// Frosted glass. What's already drawn behind a box comes through it blurred, richer and brighter,
// under the glass's own tint.
#pragma once

#include "ui/draw.h"
#include "ui/look.h"

namespace orrery::ui::glass {

// Draws a sheet of glass, in the page's pixels. Everything put in the pen's list before this shows
// through and nothing after it does. A frame can have several, and one that lies over another shows
// it. It's blurred again each time a frame is drawn, so what's behind can move.
void draw(const Pen& pen, const Box& box, float radius, const Glass& glass);

} // namespace orrery::ui::glass
