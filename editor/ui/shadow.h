// CSS box-shadow, in all the ways the look uses it: a soft shadow under something, a line round it,
// and light on an inner edge.
#pragma once

#include "ui/draw.h"
#include "ui/look.h"

#include <imgui.h>

#include <span>

namespace orrery::ui::shadow {

// Draws a rounded box's shadows, in the page's pixels, with the first on top as CSS has it. Nothing
// is drawn under the box itself but the ones that fall inside it, as the box may be see-through.
void draw(const Pen& pen, const Box& box, float radius, std::span<const Shadow> shadows);


// Shrinks and fades the shadows that a list has gained since this command of it, for something that
// grows as it opens. Each keeps its place against an origin on the screen, at this share of its
// size and of its strength.
void move(ImDrawList& list, int since, ImVec2 origin, float grown, float shown);

} // namespace orrery::ui::shadow
