#pragma once
// The command box, and the pill in the top bar that it grows out of and goes back into, as palette.js has it.
#include "pen.h"
#include "picture.h"
#include <string>

namespace palette {
    // Open, or on its way there. Nothing under it answers the pointer or the keys then.
    bool open();
    // Opens the box, or shuts it if it's open. Halfway there it turns round.
    void toggle();
    // Opens it with something typed in and no movement, for pictures.
    void begin(const std::string& words);
    // `wide` is the window's.
    void pill(const Pen& pen, float wide);
    // `wide` and `tall` are the window's. Without `glass` the sheet is a plain colour, as on the page when a browser can't blur.
    void draw(const Pen& pen, float wide, float tall, const Picture& room, bool glass);
}
