// A sample of what editor/ui draws, for looking at with no hub and no scene: the room's picture
// with a sheet of glass to open over it, an inspector whose values can be changed, every style of
// letter and every icon.
#pragma once

#include "ui/draw.h"
#include "ui/sample/lamp.h"

#include <imgui.h>

#include <optional>
#include <string>

namespace orrery::ui {

// What the sample keeps between frames.
struct Sheet {
    ImTextureID room = ImTextureID_Invalid; // the picture behind the glass
    bool moving = false;                    // whether the picture is drifting
    double along = 0;                       // seconds it has drifted for
    float scroll = 0;                       // how far down the wheel has taken it
    bool asking = false;                    // whether the command box is open
    std::string asked;                      // what's typed in it
    sample::Lamp lamp;                      // what the inspector shows

    bool animated = true;       // whether Windows has its animations turned on
    std::optional<bool> chosen; // whether things move, once a person has said
    std::string time;           // what a change is put down to, as 14:32:07
    double blink = 0;           // seconds a caret stays lit, and then as long again dark, or 0 for always lit
};


namespace sheet {

// Reads the picture and hands it to the card. notFound with path front-room.png when it isn't
// beside the program.
Result<Sheet> open(Drawing& drawing);


// Draws the sample over a window of this size, in the page's pixels. Space starts and stops the
// picture unless somebody's typing, and the wheel scrolls what the window is too short for. Esc
// shuts the command box, and Ctrl+K opens and shuts it. While it's open nothing behind it can be
// pressed, and a line that was being typed in waits as it is. Gives back how many seconds later it
// wants another frame, which is nought while anything moves, or none when it's still.
std::optional<double> draw(const Pen& pen, float width, float height, Sheet& sheet);

} // namespace sheet

} // namespace orrery::ui
