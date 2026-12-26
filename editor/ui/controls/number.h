// A number in a field, changed by dragging across it or by typing over it.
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


// The number that somebody typed, or none when the text isn't one. The whole of it has to be a
// number, with or without its mark or its unit, so 1,5 and 12abc are none.
std::optional<double> read(std::string words, const Measure& measure);


// Draws the field with its number against the right side, and gives back what a person did to it
// this frame, if they did anything. A drag keeps to the range. A typed number comes as it was
// typed, for the panel to refuse or hold. This much of the left side is for whoever asked to write
// in.
std::optional<Change> draw(const Pen& pen, const char* name, const Box& box, float taken, double value, const Measure& measure);

} // namespace orrery::ui::number
