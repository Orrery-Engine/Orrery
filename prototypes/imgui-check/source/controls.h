#pragma once
// The pieces every panel is made of, each drawn into the box it's given. A control's box is also where a press on it lands. Those that
// answer the pointer take a name, which only has to be the one of its kind in its panel.
#include "text.h"
#include <optional>
#include <span>

// What a number may be, and how it changes under the pointer.
struct Range {
    // How far it moves for each pixel the pointer travels.
    float step;
    float least = -std::numeric_limits<float>::infinity(), most = std::numeric_limits<float>::infinity();
    // Part of the text, as in 45°.
    const char* mark = "";
};

namespace controls {
    // `lit` shows the view's light along the left edge.
    void panel(const Pen& pen, const Box& box, bool lit);
    // True when a press on the box is let go over it. What ImGui says about the last item is then about this box.
    bool press(const Pen& pen, const char* name, const Box& box);
    // The sunken box behind a value. What's in it is drawn by whoever asked.
    void field(const Pen& pen, const Box& box);
    // A number that can be dragged, or clicked and typed over, with its text between `start` and `end`, held against the end. When
    // somebody has finished changing it, returns what it was before.
    std::optional<float> number(const Pen& pen, const char* name, const Box& box, float start, float end, float& value, const Range& range);
    // The same number as a slider. It glides to a value that comes from anywhere else, unless `travelling` says it's already on its way.
    std::optional<float> slider(const Pen& pen, const char* name, const Box& box, float& value, const Range& range, bool travelling);
    // An angle as a clock face, pointing up at nought.
    void dial(const Pen& pen, float x, float y, float degrees, ImU32 colour);
    void segments(const Pen& pen, const char* name, const Box& box, std::span<const char* const> choices, int& chosen);
    void swatch(const Pen& pen, const Box& box, ImU32 colour);
    void dot(const Pen& pen, float x, float y, float size, ImU32 colour);
    // A key's name in its own small box, held against `end`. Returns where it starts.
    float key(const Pen& pen, float end, float y, ImU32 line, ImU32 colour, Style style, const std::string& words);
    void button(const Pen& pen, const Box& box, const char* mark, const std::string& words);
}
