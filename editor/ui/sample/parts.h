// The parts of the sample, each in a file of its own. They're all drawn from a place in the page's
// pixels. The inspector changes the lamp, and what's chosen in a list is only said. A panel is lit
// by the view, which is where the room is.
#pragma once

#include "ui/draw.h"
#include "ui/lists.h"
#include "ui/sample/lamp.h"
#include "ui/search.h"

#include <imgui.h>

#include <optional>
#include <string>
#include <vector>

namespace orrery::ui::sample {

// The room's picture, filling a view that's let into the backdrop. It has drifted for this many
// seconds. What's drawn after it can be lit by it.
void room(const Pen& pen, const Box& box, ImTextureID picture, double along);


// What the command box's popup is called.
inline constexpr const char* commands = "command";


// The command box, a sheet of glass over the room, if it's open. It's where the page has it in a
// window of this width and height, kept inside the room as that lies before it scrolls. Everything
// drawn before it is dimmed. Gives back the name of what somebody chose, and shuts.
std::optional<std::string> command(const Pen& pen, const Box& room, float width, float height, Search& search);


// The popup that the inspector's Add component button opens, inside a window this large. Choosing a
// component gives it to the lamp. Gives back its name as a person reads it.
std::optional<std::string> components(const Pen& pen, const Box& window, Lamp& lamp, Search& search);


// Ten thousand objects, for the list to show that it can. The sheet holds them, where the editor
// will ask the world.
struct Objects {
    std::vector<std::string> names; // as a person reads them
    std::vector<std::string> small; // and in small letters, to be searched
    std::vector<int> found;         // the numbers of the ones that fit what's typed
    std::string words;              // what's typed
    lists::Held rows;
};

Objects scatter();


// The panel that lists them, with a search over it. Gives back the name of the one somebody chose.
std::optional<std::string> objects(const Pen& pen, const Box& box, const Box& view, Objects& objects);


// The prototype's inspector with its Lamp selected, whose values a person can change. A change to
// the lumens is put down to this time.
void inspector(const Pen& pen, const Box& box, const Box& view, ImTextureID picture, Lamp& lamp, const std::string& time);


// Every size and weight, in the three greys.
void letters(const Pen& pen, const Box& box, const Box& view);


// Every icon there is, the outlines and then the solid ones.
void icons(const Pen& pen, const Box& box, const Box& view);

} // namespace orrery::ui::sample
