// When the editor owes a frame. A window's loop and a script both ask here, so that a script is
// drawn the frames a person would get.
#pragma once

#include "ui/input.h"

namespace orrery::ui {

struct Due {
    // The frames drawn once something has been heard. Dear ImGui takes one or two more to settle.
    static constexpr int settling = 3;

    int left = settling; // of those
    bool moving = false; // whether the last frame asked for another

    // Something was heard.
    void heard() { left = settling; }

    // A frame was drawn, and said whether it's still moving.
    void drew(bool stillMoving) {
        moving = stillMoving;

        if (left > 0) {
            left--;
        }
    }

    // Whether what was heard still has frames coming to it.
    bool unsettled() const { return left > 0 || input::waiting(); }

    // Whether there's a frame to draw now.
    bool owed() const { return unsettled() || moving; }
};

} // namespace orrery::ui
