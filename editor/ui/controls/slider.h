// A number as a place along a track, for one that has a least and a most.
#pragma once

#include "ui/controls/control.h"

#include <optional>

namespace orrery::ui::slider {

// How far along the range a value is, from 0 to 1.
float share(double value, const Measure& measure);


// The value under a pointer that's this share of the way along, to the nearest step.
double value(float share, const Measure& measure);


// Where the knob sits on a slider, at this share of the way along and this many pixels across.
Box knob(const Box& box, float share, float size);


// Draws the slider and gives back what was done to it this frame, if anything was. The knob keeps up
// with the pointer, and glides to a value that comes from anywhere else.
std::optional<Change> draw(const Pen& pen, const char* name, const Box& box, double value, const Measure& measure);

} // namespace orrery::ui::slider
