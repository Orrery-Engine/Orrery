// What a command is called, such as Rename Lamp, for an undo button and a list of what was done.
#pragma once

#include "command/command.h"
#include "world/world.h"

#include <string>

namespace orrery {

// A title in its parts, so that the name can be swapped for something else.
struct Wording {
    std::string before, name, after;
};

// Asked of the world as it is before the command goes in, while a deleted object still has its name.
// Nothing has checked the command yet, so this takes anything and never refuses.
Wording wording(const Command& command, const World& before);
std::string title(const Command& command, const World& before); // the parts joined

} // namespace orrery
