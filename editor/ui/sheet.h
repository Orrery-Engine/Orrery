// A sample of what editor/ui draws, for looking at one piece of it at a time with no hub and no
// scene. So far that's the letters.
#pragma once

#include "ui/draw.h"

namespace orrery::ui {

// What the sample keeps between frames.
struct Sheet {
    ImTextureID room = ImTextureID_Invalid; // the picture behind the glass
    bool moving = false;                    // whether the picture is drifting
    double along = 0;                       // seconds it has drifted for
};


namespace sheet {

// Reads the picture and hands it to the card.
Result<Sheet> open(Drawing& drawing);


// Draws the sample over a window of this size, in the page's pixels. Gives back whether it's still
// moving, and so wants another frame straight away.
bool draw(const Pen& pen, float width, float height, Sheet& sheet);

} // namespace sheet

} // namespace orrery::ui
