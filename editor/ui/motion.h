// How a control moves from one value to the next, on the page's own curves, and whether anything is
// still on its way. A window where nothing moves draws no frames.
#pragma once

#include <imgui.h>

namespace orrery::ui::motion {

// A CSS cubic-bezier, by its two handles.
struct Curve {
    float x1, y1, x2, y2;
};

// What CSS uses when nothing is asked for, and the look's own, which it calls ease.
inline constexpr Curve plain{0.25f, 0.1f, 0.25f, 1};
inline constexpr Curve quick{0.2f, 0.8f, 0.2f, 1};


// How far along a curve something is once this part of its time has gone, both from 0 to 1.
float along(const Curve& curve, float part);


// Starts a frame, this many seconds after the last. When still, everything goes straight to where
// it's going.
void begin(double seconds, bool still);


// Where a value is on its way to goal, as a CSS transition that lasts this many milliseconds. The
// first time it's asked for it's at its goal already, and so is one that a frame went by without.
float ease(ImGuiID id, float goal, float lasting, const Curve& curve = plain);


// Whether anything asked for since begin is still on its way.
bool moving();

} // namespace orrery::ui::motion
