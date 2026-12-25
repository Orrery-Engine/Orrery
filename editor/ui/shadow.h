// CSS box-shadow, in all the ways the look uses it: a soft shadow under something, a line round it,
// and light on an inner edge.
#pragma once

#include "ui/draw.h"
#include "ui/look.h"

#include <span>

namespace orrery::ui::shadow {

// Draws a rounded box's shadows, in the page's pixels, with the first on top as CSS has it. Nothing
// is drawn under the box itself but the ones that fall inside it, as the box may be see-through.
void draw(const Pen& pen, const Box& box, float radius, std::span<const Shadow> shadows);

} // namespace orrery::ui::shadow
