// A number in a field, changed by dragging across it or by typing over it.
#include "ui/controls/number.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/text.h"
#include "ui/typing.h"

#include <charconv>
#include <cmath>
#include <format>
#include <string_view>
#include <system_error>

namespace orrery::ui {

// How far the pointer goes across before a press is a drag, in the page's pixels.
constexpr float slack = 3;

// The height of the line the number is on, the space from it to the field's side, and the space
// between the number and its unit.
constexpr float line = 18;
constexpr float side = 8;
constexpr float apart = 6;

// As wide as a figure, which a hyphen isn't, so that a column of numbers stays straight.
constexpr const std::string_view minus = "\u2212";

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


std::optional<double> number::read(std::string words, const Measure& measure) {
    auto trim = [&] {
        words.erase(0, words.find_first_not_of(' '));
        words.erase(words.find_last_not_of(' ') + 1);
    };

    trim();
    for (const std::string& end : {measure.mark, measure.unit}) {
        if (!end.empty() && words.ends_with(end)) {
            words.erase(words.size() - end.size());
            trim();
        }
    }

    if (words.starts_with(minus)) {
        words.replace(0, minus.size(), "-");
    } else if (words.starts_with("+") && !words.starts_with("+-")) {
        words.erase(0, 1);
    }

    double value = 0;
    const char* end = words.data() + words.size();
    auto parsed = std::from_chars(words.data(), end, value);

    // It reads inf and nan as numbers too.
    if (parsed.ec != std::errc() || parsed.ptr != end || !std::isfinite(value)) {
        return std::nullopt;
    }

    return value;
}


// What the pointer did to a field this frame.
struct Hold {
    std::optional<Change> change;
    bool lit = false; // whether it's over the field or has hold of it
};


// Hears a drag across a field, and puts the caret in when a press is let go without one.
static Hold hold(const Pen& pen, const char* name, const Box& box, double value, const Measure& measure) {
    control::press(pen, "hold", box);
    bool held = ImGui::IsItemActive();
    Hold hold{.lit = held || ImGui::IsItemHovered()};

    if (hold.lit) {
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
            hold.change = grip.give(number::dragged(grip.from, across, measure));
        }
    }

    if (ImGui::IsItemDeactivated() && !grip.moved) {
        typing::focus(ImGui::GetID(name));
    }

    return hold;
}


std::optional<Change> number::draw(const Pen& pen, const char* name, const Box& box, float taken, double value, const Measure& measure) {
    ImGui::PushID(name);

    // While it's typed in, a press is for the caret.
    bool writing = typing::active(name);
    Hold held = writing ? Hold{.lit = control::pointed(pen, box)} : hold(pen, name, box, value, measure);

    float brightness = motion::ease(ImGui::GetID("lit"), held.lit, look::fade);
    pen.fill(box, look::round, control::mix(pen.look.fill, pen.look.lit, brightness));

    float top = box.y + (box.h - line) / 2;
    float start = box.x + side + taken;
    float end = box.right() - side;

    if (!measure.unit.empty()) {
        end -= text::width(fine, measure.unit);
        text::draw(pen, fine, end, top, line, pen.look.faint, measure.unit);
        end -= apart;
    }

    std::string shown = written(value) + measure.mark;
    typing::Slot slot{
        .box = box,
        .room = {start, top, end - start, line},
        .style = body,
        .colour = pen.look.ink,
        .right = true,
    };
    auto words = typing::line(pen, name, slot, shown);

    // A number that's shown as 0.12 can be 0.125, and stays so when the text comes back to 0.12.
    if (words.done && words.words != shown) {
        auto number = read(words.words, measure);
        if (number && *number != value) {
            held.change = Change{*number, true};
        }
    }

    if (typing::active(name)) {
        control::ring(pen, box);
    }

    ImGui::PopID();
    return held.change;
}

} // namespace orrery::ui
