#pragma once
// Lucide icons, drawn by Direct2D from their own SVG at the size they'll be on screen.
#include "pen.h"

namespace icon {
    // `name` is Lucide's. The top left lands on a whole pixel, or a one pixel line would smear over two.
    void draw(const Pen& pen, const char* name, float x, float y, float size, ImU32 colour);
}
