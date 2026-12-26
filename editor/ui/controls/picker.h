// The colour picker: a square of every strength and brightness of one hue, and a strip of the hues
// under it.
#pragma once

#include "ui/colour.h"
#include "ui/controls/control.h"

#include <imgui.h>

#include <optional>

namespace orrery::ui {

// What a person did to a colour.
struct ColourChange {
    Colour value;
    bool first; // whether it starts something new to undo, and isn't more of the same picking
};


namespace picker {

// What its popup is called.
inline constexpr const char* name = "picker";


// The tint under a pointer here in a square of this hue. Past an edge it's the nearest one inside.
// Strength goes across and brightness up.
Tint aimed(const Box& square, ImVec2 pointer, double hue);


// The hue under a pointer this far across the page, in a strip that runs from 0 to 360.
double hue(const Box& strip, float across);


// Draws the popup's contents, if it's open or on its way out, inside a window this large. Gives back
// what a person did to the colour this frame, if they did anything. A drag goes on past the edges,
// and Esc in the middle of one puts the colour back. From opening to closing it's all one thing to
// undo.
std::optional<ColourChange> draw(const Pen& pen, const Box& window, const Colour& colour);

} // namespace picker

} // namespace orrery::ui
