#pragma once
// The view: the room's picture, let into the frame like a window.
#include "pen.h"
#include "picture.h"

namespace view {
    void draw(const Pen& pen, const Box& box, const Picture& room);
}
