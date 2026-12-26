// A list of rows, of which only the ones that show are drawn. It never holds the rows: it's given
// how many there are and something that draws one, so ten thousand cost what ten do. How far down a
// row lies is a double, and only what's left after the scroll is taken off becomes a float.
#pragma once

#include "ui/draw.h"

#include <imgui.h>

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace orrery::ui::lists {

// A space over one row, for the name of the group that starts there. It can't be lit or chosen.
struct Heading {
    int row = 0;
    float tall = 0;
};


// What a list is made of, in the page's pixels.
struct Rows {
    int count = 0;
    float tall = 0;                         // of one row
    std::span<const Heading> headings = {}; // from the top down, and few
    float corner = 0;                       // of the light on the lit row
    ImU32 light = 0, bar = 0;               // the colours of that light and of the scrollbar
};


// What a list keeps between frames. Whoever owns the list holds it, and starts it afresh when the
// rows change.
struct Held {
    int lit = 0;
    double down = 0; // how far it's scrolled
};


// How far down a row starts, and how tall the whole list is.
double top(const Rows& rows, int row);
double whole(const Rows& rows);


// The row this far down, or the next one when that's on a heading. It's the count past the end.
int at(const Rows& rows, double down);


// The rows that show in this height, from first to before last. One counts as showing when its
// heading does.
struct Shown {
    int first = 0, last = 0;
};

Shown shown(const Rows& rows, double down, float height);


// The lit row after one step this way, which goes round at the ends, and after a page, which stops
// there.
int stepped(int lit, int by, int count);
int paged(int lit, int by, int count);


// The scroll that keeps a row in sight with a little of the next one, moved no further than it
// takes.
double sight(const Rows& rows, int row, double down, float height);


// A row to draw: which it is, where it is, and whether it's the lit one. Whoever draws a row that
// has a heading draws that too, in the space over the box.
struct Row {
    int number;
    Box box;
    bool lit;
};

// Draws a list in a box, and gives back the row somebody chose, by Enter or by a press let go on
// it. keys is whether the arrows and Enter are for this list, as they are while the search field
// over it has the caret. Tab stops at the list too, and then it has the keys itself.
std::optional<int> draw(const Pen& pen, const char* name, const Box& box, const Rows& rows, Held& held, bool keys,
                        const std::function<void(const Row&)>& paint);


// Says that a frame is starting.
void begin();


// Where the list is that Tab has come to in this frame, in the screen's pixels, for whoever has to
// bring it into sight.
std::optional<Box> arrived();


// Whether the pointer is over a list that scrolls, going by where the lists were in the last frame.
// The wheel is for that list then.
bool pointed();


// A list drawn in this frame, for whoever reports on the sheet.
struct Seen {
    std::string name;
    int count = 0;
    int drawn = 0; // how many of its rows
    int lit = 0;
    double down = 0;
};

const std::vector<Seen>& seen();

} // namespace orrery::ui::lists
