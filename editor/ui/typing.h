// A line of text that can be typed in. Dear ImGui keeps the letters, the keys, undo and the
// clipboard. The words, the caret, the selection and where a press lands are ours, as Dear ImGui
// measures letters its own way and only knows text that starts at the left. There's never more than
// one caret.
#pragma once

#include "ui/draw.h"
#include "ui/text.h"

#include <imgui.h>

#include <optional>
#include <string>

namespace orrery::ui::typing {

// Where a line goes and how it's written.
struct Slot {
    Box box;  // where a press lands
    Box room; // where the words go, one line of their style high
    Style style = body;
    ImU32 colour = 0;
    bool right = false; // whether the words stand against the room's right side
    bool whole = false; // whether a double click, or a press beside the words, takes all of them
};


// What a line holds after a frame.
struct Line {
    std::string words;
    bool done = false; // whether somebody has typed in it and finished. Escape isn't finishing
};


// Draws a line that holds these words, or whatever is being typed in it. A press goes to what was
// put over the box before it, if anything was, unless the line has the caret.
Line line(const Pen& pen, const char* name, const Slot& slot, const std::string& words);


// Whether the line of this name has the caret, and whether any line has.
bool active(const char* name);
bool busy();


// Whether a line shows what's being typed: it has the caret or is given it in this frame, or it
// waits for a popup to give it back.
bool open(const char* name);


// Says that a button is down which puts the caret in a line if it's let go where it is. Whatever's
// typed meanwhile is for that line, and waits.
void expect();


// Says that a button is down on a control. Unless expect is said too, whatever's typed before it's
// let go is for nobody and is dropped, or a Tab would open a field in the middle of a drag.
void hold();


// Puts the caret in a line from the next frame, with everything selected, or where it was last if
// it's to be kept.
void focus(ImGuiID id, bool keep = false);


// Takes the caret out of the line that has it, for a popup. What was typed isn't finished: the line
// goes on showing it, and back puts the caret in again with the same letters selected, once no
// button is down. With no such line, back has Tab go on from where it was.
void leave();
void back();


// The line that has the caret. The selection runs from where it was begun to the caret, counted in
// letters, and the two are the same when nothing's selected.
struct Place {
    std::string name, words;
    int from = 0, to = 0;
};

std::optional<Place> place();


// Where the line is that got the caret in this frame, for whoever has to scroll to it.
std::optional<Box> arrived();


// How many seconds a caret stays lit, and then as long again dark, or 0 for one that never blinks.
// It's told at each frame, as a person can change it in Windows.
void pace(double blink);


// How many seconds from now the caret needs a frame, or none when it needs no more.
std::optional<double> rest();


// For queue, which starts the frames. moving is whether the caret is on its way to a line that
// can't hear every key yet. pressed is whether a button is down that has yet to say where the caret
// goes, and holding is whether one is down on a control that takes no typing. outside is whether
// the pointer is off the line that has the caret. begin says that a frame is starting, and end
// takes the caret out and finishes what was typed.
bool moving();
bool pressed();
bool holding();
bool outside();
void begin();
void end();

} // namespace orrery::ui::typing
