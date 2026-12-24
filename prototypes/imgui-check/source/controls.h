#pragma once
// The pieces every panel is made of, each drawn into the box it's given. A control's box is also where a press on it would land,
// so what happens under the pointer can be added here without touching a panel's layout.
#include "text.h"
#include <span>

namespace controls {
    void panel(const Pen& pen, const Box& box);
    // The sunken box behind a value. What's in it is drawn by whoever asked.
    void field(const Pen& pen, const Box& box);
    // A number, or a word, held against the right end of a field. Returns where it starts.
    float right(const Pen& pen, const Box& field, float end, Style style, ImU32 colour, const std::string& words);
    // An angle as a clock face, pointing up at nought.
    void dial(const Pen& pen, float x, float y, float degrees, ImU32 colour);
    void segments(const Pen& pen, const Box& box, std::span<const char* const> choices, int chosen);
    // `at` runs from 0 to 1.
    void slider(const Pen& pen, const Box& box, float at);
    void swatch(const Pen& pen, const Box& box, ImU32 colour);
    void dot(const Pen& pen, float x, float y, float size, ImU32 colour);
    // A key's name in its own small box, held against `end`. Returns where it starts.
    float key(const Pen& pen, float end, float y, ImU32 line, ImU32 colour, Style style, const std::string& words);
    void button(const Pen& pen, const Box& box, const char* mark, const std::string& words);
}
