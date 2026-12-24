#pragma once
// How things move: the page's springs and CSS transitions, and whether anything is still on its way. A window that's still sleeps.
#include <imgui.h>

namespace motion {
    // A CSS cubic-bezier. `plain` is what CSS uses when nothing is asked for, and `quick` is the look's `--ease`.
    struct Curve {
        float x1, y1, x2, y2;
    };
    constexpr Curve plain{0.25f, 0.1f, 0.25f, 1}, quick{0.2f, 0.8f, 0.2f, 1};

    struct Spring {
        float at, speed, pull;
    };

    // Starts a frame at `now`, in seconds. When `still`, everything goes straight to where it's going.
    void begin(double now, bool still);
    double now();
    bool still();
    // Where a value is on its way to `goal`, as a CSS transition of so many milliseconds. It starts out at its first goal.
    float ease(ImGuiID id, float goal, float lasting, Curve curve = plain);
    // Moves a spring on by the time since the last frame.
    void pull(Spring& spring, float goal);
    // Something that moves by itself says so for every frame it does.
    void busy();
    // Asks for a frame in so many seconds, for something that changes and then rests, such as a caret.
    void wake(double after);
    // How long the window may sleep after this frame. Nought while anything moves.
    double rest();
}
