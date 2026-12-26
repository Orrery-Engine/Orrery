// A patch of a colour that's pressed to change it.
#pragma once

#include "ui/colour.h"
#include "ui/controls/control.h"

#include <imgui.h>

namespace orrery::ui::swatch {

// A light's colour as Dear ImGui draws it.
ImU32 paint(const Colour& colour);


// Draws the patch and gives back whether it was pressed. It grows a little under the pointer. While
// what it opened is open, it has a ring round it.
bool draw(const Pen& pen, const char* name, const Box& box, const Colour& colour, bool open);

} // namespace orrery::ui::swatch
