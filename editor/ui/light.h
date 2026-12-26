// The view's light on the frame round it. The side of a panel that faces the view glows with what
// the nearest part of the picture gives off, and is plain where the picture is dark.
#pragma once

#include "ui/draw.h"

namespace orrery::ui::light {

// Takes the light from what's in the view so far, in the page's pixels, for everything drawn after
// it in this frame. It comes straight after the picture, or whatever floats over it gives light too.
void take(const Pen& pen, const Box& view);


// The light that falls on the backdrop at both sides of the view, and under it over the box called
// under. That one is level in the gap at the foot of a window, and has to fade out where the window
// goes on. The page has the light over the shadow of the panels on the left and under that of the ones
// on the right, so it comes between the two. Panels that stand under the view come after it.
void spill(const Pen& pen, const Box& view, const Box& under, bool fades);


// A panel's face and the line round it, lit on the side where the view is.
void face(const Pen& pen, const Box& box, const Box& view);

} // namespace orrery::ui::light
