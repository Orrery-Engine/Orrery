// A line of words that can be written over, such as a name.
#include "ui/controls/words.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/typing.h"

namespace orrery::ui {

// The height of the line the words are on, which fits the largest style, and the space from them to
// each side of the field.
constexpr float line = 24;
constexpr float side = 8;


std::optional<std::string> words::draw(const Pen& pen, const char* name, const Box& box, Style style, const std::string& value) {
    ImGui::PushID(name);

    bool lit = typing::active(name) || control::pointed(pen, box);
    float brightness = motion::ease(ImGui::GetID("lit"), lit, look::fade);
    pen.fill(box, look::round, control::mix(0, pen.look.fill, brightness));

    typing::Slot slot{
        .box = box,
        .room = {box.x + side, box.y + (box.h - line) / 2, box.w - 2 * side, line},
        .style = style,
        .colour = pen.look.ink,
    };
    auto written = typing::line(pen, name, slot, value);

    if (typing::active(name)) {
        control::ring(pen, box);
    }

    ImGui::PopID();
    bool changed = written.done && written.words != value;
    return changed ? std::optional(written.words) : std::nullopt;
}

} // namespace orrery::ui
