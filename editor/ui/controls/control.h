// What the controls share. A control holds no value. It's given the one to show, and gives back a
// change when a person makes one, for its panel to do something about.
#pragma once

#include "ui/draw.h"

#include <limits>
#include <optional>
#include <string>

namespace orrery::ui {

// What a person did to a number.
struct Change {
    double value;
    bool first; // whether it starts something new to undo, and isn't more of the same drag
};


// What a number measures: how far it moves for each pixel the pointer goes, what it may be, and
// what's written after it.
struct Measure {
    double step = 0.01;
    double least = -std::numeric_limits<double>::infinity();
    double most = std::numeric_limits<double>::infinity();
    std::string mark; // straight after the figures, as in 45°
    std::string unit; // apart from them and quieter, as in 450 lm

    // A number brought inside the range, on two decimals.
    double inside(double number) const;
};


// A number that the pointer has hold of.
struct Grip {
    double from = 0;    // what it was at the press
    double last = 0;    // what was given back last, or else what it was at the press
    bool moved = false; // whether the pointer has gone far enough for a drag
    bool given = false; // whether any change has been given back

    // The change that takes it to this value, or none when it's there already. It's compared with
    // the last one given and not with what's shown, as that can come back late.
    std::optional<Change> give(double value);
};


namespace control {

// A colour this part of the way from one to another, as a browser fades between them.
ImU32 mix(ImU32 from, ImU32 to, float part);


// Takes presses on a box, under a name that's the only one of its kind in its panel. Gives back
// whether one was let go over it. What Dear ImGui says of its last item is then about this box.
bool press(const Pen& pen, const char* name, const Box& box);


// Whether Esc was pressed in the middle of a drag, asked by the control that's held and straight
// after its press. It lets go of the control then, though the button is still down.
bool dropped();


// Whether the pointer is over a box that takes typing, where a press is for the line in it and
// press can't be asked.
bool pointed(const Pen& pen, const Box& box);


// The sunken box behind a value.
void field(const Pen& pen, const Box& box);


// The line round a field that's being typed in.
void ring(const Pen& pen, const Box& box);

} // namespace control

} // namespace orrery::ui
