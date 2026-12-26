// The shapes that more than one part of the sample is drawn with.
#pragma once

#include "ui/draw.h"

#include <string>

namespace orrery::ui::sample {

// A panel resting on the backdrop: its shadow, the line round it and its face, lit by the view.
void panel(const Pen& pen, const Box& box, const Box& view);


// The title a panel opens with, and something quieter after it.
void header(const Pen& pen, const Box& box, const std::string& title, const std::string& aside);


// A key's name in a box of its own, ending at right and in the middle of a line of the page's
// normal height that starts at top. Gives back where it begins.
float key(const Pen& pen, float right, float top, ImU32 line, ImU32 colour, const std::string& name);

} // namespace orrery::ui::sample
