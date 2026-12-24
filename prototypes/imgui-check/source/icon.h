#pragma once
// Phosphor icons, drawn by Direct2D from their own SVG at the size they'll be on screen.
#include "pen.h"

namespace icon {
    // `name` is Phosphor's. The top left lands on a whole pixel, as it does in a browser.
    void draw(const Pen& pen, const char* name, float x, float y, float size, ImU32 colour);
}
