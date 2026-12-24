#pragma once
// Whether anything moves. Windows decides until the person says otherwise, and a small bar offers them the choice.
#include "pen.h"

enum class Movement { system, on, off };

namespace quiet {
    // Whether Windows has its animations turned off.
    bool asked();
    // The bar over the view's foot, for as long as Windows asks for no movement and nobody has chosen. `wide` and `tall` are the window's.
    void draw(const Pen& pen, float wide, float tall, Movement& movement);
}
