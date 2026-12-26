// The parts of the sample, each in a file of its own. They're all drawn from a place in the page's
// pixels, and only the inspector does anything yet. A panel is lit by the view, which is where the
// room is.
#pragma once

#include "ui/draw.h"
#include "ui/sample/lamp.h"

#include <imgui.h>

#include <string>

namespace orrery::ui::sample {

// The room's picture, filling a view that's let into the backdrop. It has drifted for this many
// seconds. What's drawn after it can be lit by it.
void room(const Pen& pen, const Box& box, ImTextureID picture, double along);


// The command box, a sheet of glass over the room. It's where the page has it in a window of this
// width and height, kept inside the room as that lies before it scrolls. Everything drawn before it
// is dimmed. Its line has the caret and holds these words. Gives back what they are now.
std::string command(const Pen& pen, const Box& room, float width, float height, const std::string& asked);


// The prototype's inspector with its Lamp selected, whose values a person can change. A change to
// the lumens is put down to this time.
void inspector(const Pen& pen, const Box& box, const Box& view, ImTextureID picture, Lamp& lamp, const std::string& time);


// Every size and weight, in the three greys.
void letters(const Pen& pen, const Box& box, const Box& view);


// Every icon there is, the outlines and then the solid ones.
void icons(const Pen& pen, const Box& box, const Box& view);

} // namespace orrery::ui::sample
