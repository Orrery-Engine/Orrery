// A panel that floats over the rest for a moment, out of the control that opened it. There's one at
// a time. While it's open it has the keys, and nothing behind it can be pressed.
#pragma once

#include "ui/draw.h"

#include <optional>
#include <string>

namespace orrery::ui::popup {

// Opens the popup of this name out of a control's box, and shuts any other. The caret leaves the
// line that was being typed in, which waits as it is.
void open(const char* name, const Box& from);


// Shuts the one that's open, and gives the keys back to what opened it.
void shut();


// Whether this one is open. One that's fading out isn't. With no name, whether any is.
bool shown(const char* name);
bool shown();


// The name of the one that's open, for whoever reports on the sheet.
std::optional<std::string> which();


// Where a popup goes, and whether that's over what opened it and not under it.
struct Place {
    Box box;
    bool over = false;
};

// Places a popup of this size beside a control's box, inside a window. It goes under the control if
// there's room, and over it if there isn't.
Place place(const Box& from, float width, float height, const Box& window);


// The tallest that a popup out of this box can be without leaving the window or covering the box.
float tallest(const Box& from, const Box& window);


// The same for the contents of the one that's open, once its padding has been taken off.
float room(float padding, const Box& window);


// What to draw a popup's contents with, and where they go: inside its padding.
struct Pane {
    Pen pen;
    Box box;
};

// Draws the popup's panel round contents of this size, if it's open or on its way out, inside a
// window this large. end goes after the contents, and only when begin gave a pane.
std::optional<Pane> begin(const Pen& pen, const char* name, float width, float height, float padding, const Box& window);
void end();


// Shuts the popup that's open if this frame has an Escape or a press outside its panel. begin does
// it, so it's only for a popup that draws a panel of its own, as the command box does, and it goes
// before the contents.
void hear(const Pen& pen, const Box& panel);


// Keeps the caret in a popup's one line for as long as the popup is open, whatever else is pressed.
// Call it straight after the line of this name is drawn.
void keep(const char* line);

} // namespace orrery::ui::popup
