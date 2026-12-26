// A row of choices with one picked, such as Point, Spot and Sun.
#pragma once

#include "ui/controls/control.h"

#include <optional>
#include <span>

namespace orrery::ui::segments {

// Where a choice sits in the row. The index can fall between two, for the thumb on its way.
Box place(const Box& row, int count, float index);


// Draws the row and gives back the choice pressed this frame, if there was one.
std::optional<int> draw(const Pen& pen, const char* name, const Box& row, std::span<const char* const> choices, int picked);

} // namespace orrery::ui::segments
