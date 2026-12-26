// When the editor owes a frame. A window's loop and a script both ask here, so that a script is
// drawn the frames a person would get. Each keeps a clock of its own.
#pragma once

#include "ui/input.h"
#include "ui/queue.h"

#include <algorithm>
#include <optional>
#include <utility>

namespace orrery::ui {

struct Due {
    // The frames drawn once something has been heard. Dear ImGui takes one or two more to settle.
    static constexpr int settling = 3;

    int left = settling; // of those

    // How many seconds after the last frame that one wanted another, or none.
    std::optional<double> wanted;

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
        if (input.kind == Kind::pointer || input.kind == Kind::button || input.kind == Kind::wheel) {
            pointer = place;
        }
        // Dear ImGui forgets the pointer when the window loses the front.
        if (input.kind == Kind::front) {
            pointer.reset();
        }

        left = settling;
    }

    // A frame was drawn, and said how many seconds later it wants another, if it does.
    void drew(std::optional<double> next) {
        wanted = next;

        if (left > 0) {
            left--;
        }
    }

    // Whether what was heard still has frames coming to it.
    bool unsettled() const { return left > 0 || queue::waiting(); }

    // How many seconds are left until the next frame, this long after the last one. Nought is now,
    // and none is not until something's heard.
    std::optional<double> rest(double since) const {
        if (unsettled()) {
            return 0;
        }
        if (!wanted) {
            return std::nullopt;
        }

        return std::max(0.0, *wanted - since);
    }
};

} // namespace orrery::ui
