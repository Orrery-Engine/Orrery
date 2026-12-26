// Text in the look's sizes and weights, placed the way a line of CSS text is.
#pragma once

#include "core/error.h"
#include "ui/draw.h"

#include <imgui.h>

#include <string>

namespace orrery::ui {

// The sizes are look's little for the first three, normal for the next two and large for the rest.
// typed is for a line that somebody is typing, such as a command.
enum Style { fine, fineStrong, fineBold, body, strong, typed, title };


namespace text {

// Opens the fonts, for a scale and for look's strong weight. Call it before the first frame and
// again between two frames when either changes. notFound with path font when Windows hasn't got the
// font. The fonts are in the open Drawing's atlas, and a program has one Drawing.
Result<Ok> load(float scale, int heavy);


// How wide some words are, in the page's pixels.
float width(Style style, const std::string& words);


// How far from the first letter the one that starts at this byte is.
float until(Style style, const std::string& words, int byte);


// The place between two letters that's nearest to this far from the first one, as a byte.
int at(Style style, const std::string& words, float x);


// The words, or as many of their letters as go in this much room with three dots after them. It's
// the dots alone when there's room for nothing else.
std::string fit(Style style, const std::string& words, float room);


// From the top of the tallest letter to the foot of the lowest, which is how tall a caret is.
float tall(Style style);


// Draws words from x, in a line of this height whose top is at y, all in the page's pixels.
void draw(const Pen& pen, Style style, float x, float y, float line, ImU32 colour, const std::string& words);

} // namespace text

} // namespace orrery::ui
