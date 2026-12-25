// When the editor owes a frame. A window's loop and a script both ask here, so that a script is
// drawn the frames a person would get.
#pragma once

#include "ui/input.h"

#include <optional>
#include <utility>

namespace orrery::ui {

struct Due {
    // The frames drawn once something has been heard. Dear ImGui takes one or two more to settle.
    static constexpr int settling = 3;

    int left = settling; // of those
    bool moving = false; // whether the last frame asked for another

    // Where the pointer was last heard to be, in pixels.
    std::optional<std::pair<double, double>> pointer;

    // Something was heard. Windows sends the pointer's place when nothing has moved, and that's
    // no news.
    void heard(const window::Input& input) {
        using Kind = window::Input::Kind;
        std::pair place{input.x, input.y};

        if (input.kind == Kind::pointer && pointer == place) {
            return;
        }
        if (input.kind == Kind::pointer || input.kind == Kind::button ||
            input.kind == Kind::wheel) {
            pointer = place;
        }
        // Dear ImGui forgets the pointer when the window loses the front.
        if (input.kind == Kind::front) {
            pointer.reset();
        }

        left = settling;
    }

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
