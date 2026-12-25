// The parts of the sample, each in a file of its own. They're all drawn from a place in the page's
// pixels and none of them does anything yet.
#pragma once

#include "ui/draw.h"

#include <imgui.h>

namespace orrery::ui::sample {

// The room's picture, filling a view that's let into the backdrop. It has drifted for this many
// seconds.
void room(const Pen& pen, const Box& box, ImTextureID picture, double along);


// The command box, a sheet of glass over the room. It's where the page has it in a window of this
// width and height, kept inside the room. Everything drawn before it is dimmed.
void command(const Pen& pen, const Box& room, float width, float height);


// The words of the prototype's inspector, with its Lamp selected.
void inspector(const Pen& pen, const Box& box, ImTextureID picture);


// Every size and weight, in the three greys.
void letters(const Pen& pen, const Box& box);


// Every icon there is, the outlines and then the solid ones.
void icons(const Pen& pen, const Box& box);

} // namespace orrery::ui::sample
