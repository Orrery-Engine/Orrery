// A row of choices with one picked, such as Point, Spot and Sun.
#include "ui/controls/segments.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/shadow.h"
#include "ui/text.h"

namespace orrery::ui {

// Pixels between two choices, and between a choice and the edge of the row.
constexpr float gap = 2;

// Pixels from the top of a choice to its word, and the height of that word's line.
constexpr float drop = 3;
constexpr float line = 18;


Box segments::place(const Box& row, int count, float index) {
    float width = (row.w - gap * float(count + 1)) / float(count);

    return {row.x + gap + index * (width + gap), row.y + gap, width, row.h - 2 * gap};
}


std::optional<int> segments::draw(const Pen& pen, const char* name, const Box& row, std::span<const char* const> choices, int picked) {
    ImGui::PushID(name);
    int count = int(choices.size());

    control::field(pen, row);

    // Every choice is asked before anything is drawn, as the thumb lies under their words.
    std::optional<int> pressed;
    std::optional<int> hovered;

    for (int index = 0; index < count; index++) {
        if (control::press(pen, choices[index], place(row, count, float(index)))) {
            pressed = index;
        }

        if (ImGui::IsItemHovered()) {
            hovered = index;
        }
    }

    float sliding = motion::ease(ImGui::GetID("thumb"), float(picked), look::slide, motion::quick);
    Box thumb = place(row, count, sliding);

    shadow::draw(pen, thumb, look::tight, pen.look.thumbShadow);
    pen.fill(thumb, look::tight, pen.look.thumb);

    for (int index = 0; index < count; index++) {
        ImGui::PushID(index);

        Box box = place(row, count, float(index));
        bool bright = index == picked || index == hovered;
        float brightness = motion::ease(ImGui::GetID("bright"), bright, look::fade);

        float left = box.x + (box.w - text::width(body, choices[index])) / 2;
        ImU32 colour = control::mix(pen.look.dim, pen.look.ink, brightness);

        text::draw(pen, body, left, box.y + drop, line, colour, choices[index]);

        ImGui::PopID();
    }

    ImGui::PopID();
    return pressed;
}

} // namespace orrery::ui
