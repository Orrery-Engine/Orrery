// The field that somebody types in to narrow a list.
#pragma once

#include "ui/draw.h"
#include "ui/lists.h"

#include <string>

namespace orrery::ui {

// What a popup with a search keeps between frames.
struct Search {
    std::string words;
    lists::Held rows;
    std::string chosen; // what somebody chose from it, which goes on showing while the popup fades
    bool open = false;  // whether its popup was, in the last frame
};


namespace search {

// Draws the field, holding these words, and gives back what they are now. With nothing typed it
// shows the hint. Escape empties it. In a popup, call popup::keep after it.
std::string field(const Pen& pen, const char* name, const Box& box, const char* hint, const std::string& words);


// Empties a popup's search when the popup of this name has just opened. Call it in every frame.
void refresh(Search& search, const char* name);


// Takes the words a line holds now. When they've changed the list starts from its top again.
void take(Search& search, const std::string& words);

} // namespace search

} // namespace orrery::ui
