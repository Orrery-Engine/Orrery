// A colour as six figures in a field that can be typed over.
#include "ui/controls/hex.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/text.h"
#include "ui/typing.h"

#include <string>

namespace orrery::ui {

// The height of the line the figures are on, the space from the field's sides to what's in it, and
// the space between the mark and the figures.
constexpr float line = 18;
constexpr float side = 8;
constexpr float apart = 6;

// What stands ahead of the figures.
constexpr const char* mark = "#";


std::optional<Colour> hex::draw(const Pen& pen, const char* name, const Box& box, const Colour& value) {
    ImGui::PushID(name);

    float brightness = motion::ease(ImGui::GetID("lit"), control::pointed(pen, box), look::fade);
    pen.fill(box, look::round, control::mix(pen.look.fill, pen.look.lit, brightness));

    float top = box.y + (box.h - line) / 2;
    float left = box.x + side;
    text::draw(pen, fineStrong, left, top, line, pen.look.faint, mark);

    float start = left + text::width(fineStrong, mark) + apart;
    typing::Slot slot{
        .box = box,
        .room = {start, top, box.right() - side - start, line},
        .style = body,
        .colour = pen.look.ink,
        .whole = true,
    };
    std::string figures = colour::hex(value);
    auto words = typing::line(pen, name, slot, figures);

    if (typing::open(name)) {
        control::ring(pen, box);
    }

    ImGui::PopID();
    auto written = words.done ? colour::read(words.words) : std::nullopt;

    // The figures are compared, as a picked colour lies between two of them. Typing the same six over
    // it would otherwise move it a little and count as a change.
    bool changed = written && colour::hex(*written) != figures;
    return changed ? written : std::nullopt;
}

} // namespace orrery::ui
