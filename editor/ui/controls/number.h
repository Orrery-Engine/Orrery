// A number in a field, changed by dragging across it.
#pragma once

#include "ui/controls/control.h"

#include <optional>
#include <string>

namespace orrery::ui::number {

// What a drag comes to, from what the number was at the press and how far the pointer has gone
// across since, in the page's pixels.
double dragged(double from, float across, const Measure& measure);


// How a number is written: at most two decimals, and a real minus sign.
std::string written(double value);


// Draws the field with its number against the right side, and gives back what a drag did to it this
// frame, if it did anything. The left side is for whoever asked to write in.
std::optional<Change> draw(const Pen& pen, const char* name, const Box& box, double value, const Measure& measure);

} // namespace orrery::ui::number
