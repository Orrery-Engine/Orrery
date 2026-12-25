// A number in a field, changed by dragging across it.
#include "ui/controls/number.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/text.h"

#include <cmath>
#include <format>

namespace orrery::ui {

// How far the pointer goes across before a press is a drag, in the page's pixels.
constexpr float slack = 3;

// The height of the line the number is on, the space from it to the field's side, and the space
// between the number and its unit.
constexpr float line = 18;
constexpr float side = 8;
constexpr float apart = 6;

// As wide as a figure, which a hyphen isn't, so that a column of numbers stays straight.
constexpr const char* minus = "\u2212";

// The number in hand. There's one pointer, so there's never a second.
static Grip grip;


double number::dragged(double from, float across, const Measure& measure) {
    double moved = double(across) * measure.step;

    return measure.inside(from + moved);
}


std::string number::written(double value) {
    std::string words = std::format("{:.2f}", value);
    words.erase(words.find_last_not_of('0') + 1);
    if (words.back() == '.') {
        words.pop_back();
    }

    if (words == "-0") {
        return "0";
    }
    if (words.front() == '-') {
        words.replace(0, 1, minus);
    }

    return words;
}


std::optional<Change> number::draw(const Pen& pen, const char* name, const Box& box, double value, const Measure& measure) {
    ImGui::PushID(name);
    std::optional<Change> change;

    control::press(pen, "hold", box);
    bool held = ImGui::IsItemActive();
    bool lit = held || ImGui::IsItemHovered();

    if (lit) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (ImGui::IsItemActivated()) {
        grip = {.from = value, .last = value};
    }

    if (held) {
        const ImGuiIO& io = ImGui::GetIO();
        float across = (io.MousePos.x - io.MouseClickedPos[ImGuiMouseButton_Left].x) / pen.scale;

        if (std::abs(across) >= slack) {
            grip.moved = true;
        }
        if (grip.moved) {
            change = grip.give(dragged(grip.from, across, measure));
        }
    }

    float brightness = motion::ease(ImGui::GetID("lit"), lit, look::fade);
    pen.fill(box, look::round, control::mix(pen.look.fill, pen.look.lit, brightness));

    float top = box.y + (box.h - line) / 2;
    float end = box.right() - side;

    if (!measure.unit.empty()) {
        end -= text::width(fine, measure.unit);
        text::draw(pen, fine, end, top, line, pen.look.faint, measure.unit);
        end -= apart;
    }

    std::string words = written(value) + measure.mark;
    text::draw(pen, body, end - text::width(body, words), top, line, pen.look.ink, words);

    ImGui::PopID();
    return change;
}

} // namespace orrery::ui
