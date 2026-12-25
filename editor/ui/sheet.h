// A sample of what editor/ui draws, for looking at one piece of it at a time with no hub and no
// scene. So far that's the letters.
#pragma once

#include "ui/draw.h"

namespace orrery::ui::sheet {

// Draws the sample over a window of this size, in the page's pixels. It has room for everything
// from 1280 by 660.
void draw(const Pen& pen, float width, float height);

} // namespace orrery::ui::sheet
