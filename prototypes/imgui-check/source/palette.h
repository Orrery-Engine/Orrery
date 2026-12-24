#pragma once
// The command box, open over the rest of the window with "la" typed in it.
#include "pen.h"
#include "picture.h"

namespace palette {
    // `wide` and `tall` are the window's. Without `glass` the sheet is a plain colour, as on the page when a browser can't blur.
    void draw(const Pen& pen, float wide, float tall, const Picture& room, bool glass);
}
