// A sample of what editor/ui draws, for looking at with no hub and no scene: the room's picture
// under a sheet of glass, the inspector's words, every style of letter and every icon.
#pragma once

#include "ui/draw.h"

#include <imgui.h>

namespace orrery::ui {

// What the sample keeps between frames.
struct Sheet {
    ImTextureID room = ImTextureID_Invalid; // the picture behind the glass
    bool moving = false;                    // whether the picture is drifting
    double along = 0;                       // seconds it has drifted for
    float scroll = 0;                       // how far down the wheel has taken it
    bool asking = true;                     // whether the command box is open
};


namespace sheet {

// Reads the picture and hands it to the card. notFound with path front-room.png when it isn't
// beside the program.
Result<Sheet> open(Drawing& drawing);


// Draws the sample over a window of this size, in the page's pixels. Space starts and stops the
// picture, and the wheel scrolls what the window is too short for. Esc shuts the command box, and
// Ctrl+K opens and shuts it. Gives back whether the picture is still moving, and so wants another
// frame straight away.
bool draw(const Pen& pen, float width, float height, Sheet& sheet);

} // namespace sheet

} // namespace orrery::ui
