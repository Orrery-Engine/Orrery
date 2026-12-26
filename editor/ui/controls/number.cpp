// A number in a field, changed by dragging across it or by typing over it.
#include "ui/controls/number.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/text.h"
#include "ui/typing.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <string_view>
#include <system_error>

namespace orrery::ui {

// The height of the line the number is on, the space from it to the field's side, and the space
// between the number and its unit.
constexpr float line = 18;
constexpr float side = 8;
constexpr float apart = 6;

// As wide as a figure, which a hyphen isn't, so that a column of numbers stays straight.
constexpr const std::string_view minus = "\u2212";

// From here up and from here down, exact writes a number with an e, as JavaScript does. Between
// them it takes 30 characters at the most.
constexpr double huge = 1e21;
constexpr double tiny = 1e-6;
constexpr size_t longest = 40;

// How many figures stand between the commas of a large number.
constexpr size_t thousands = 3;

// The number in hand. There's one pointer, so there's never a second.
static Grip grip;


double number::dragged(double from, float across, const Measure& measure) {
    double moved = double(across) * measure.step;

    return measure.inside(from + moved);
}


// Puts the real minus sign in for the hyphen.
static std::string signs(std::string words) {
    if (words.front() == '-') {
        words.replace(0, 1, minus);
    }

    return words;
}


std::string number::written(double value) {
    std::string words = std::format("{:.2f}", value);
    words.erase(words.find_last_not_of('0') + 1);
    if (words.back() == '.') {
        words.pop_back();
    }

    return words == "-0" ? "0" : signs(words);
}


std::string number::exact(double value) {
    double size = std::abs(value);
    if (size == 0) {
        return "0";
    }
    if (size >= huge || size < tiny) {
        return signs(std::format("{}", value));
    }

    // The fewest figures that read back as the same number.
    char figures[longest];
    auto end = std::to_chars(figures, figures + longest, value, std::chars_format::fixed).ptr;
    return signs(std::string(figures, end));
}


// Takes a comma for the point, where it can't be there to part thousands. With three figures after
// it and something other than 0 before, it could be either, and it's left for read to refuse.
static std::string pointed(std::string words) {
    size_t comma = words.find(',');
    bool alone = words.find_first_of(",.", comma + 1) == std::string::npos && words.find('.') == std::string::npos;
    if (comma == std::string::npos || !alone) {
        return words;
    }

    size_t end = std::min(words.find_first_not_of("0123456789", comma + 1), words.size());
    bool nought = words.substr(0, comma).find_first_not_of("-0") == std::string::npos;
    if (nought || end - comma - 1 != thousands) {
        words[comma] = '.';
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
    words = pointed(words);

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

    if (held && control::dropped()) {
        hold.change = grip.give(grip.from);
    } else if (held) {
        const ImGuiIO& io = ImGui::GetIO();
        float across = (io.MousePos.x - io.MouseClickedPos[ImGuiMouseButton_Left].x) / pen.scale;

        if (std::abs(across) >= look::slack) {
            grip.moved = true;
        }
        if (grip.moved) {
            hold.change = grip.give(number::dragged(grip.from, across, measure));
        } else {
            typing::expect();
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

    std::string shown = (typing::open(name) ? exact(value) : written(value)) + measure.mark;
    typing::Slot slot{
        .box = box,
        .room = {start, top, end - start, line},
        .style = body,
        .colour = pen.look.ink,
        .right = true,
        .whole = true,
    };
    auto words = typing::line(pen, name, slot, shown);

    if (words.done) {
        auto number = read(words.words, measure);
        if (number && *number != value) {
            held.change = Change{*number, true};
        }
    }

    if (typing::open(name)) {
        control::ring(pen, box);
    }

    ImGui::PopID();
    return held.change;
}

} // namespace orrery::ui
