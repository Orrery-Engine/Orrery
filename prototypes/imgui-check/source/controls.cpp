#include "controls.h"
#include "icon.h"
#include "look.h"
#include "motion.h"
#include "surface.h"
#include "typing.h"
#include <charconv>
#include <format>
#include <numbers>

// How far the pointer goes across before a press on a number is a drag, in the page's pixels.
static constexpr float slack = 3;

// The number the pointer is holding: what it was when the press began, and whether it has been dragged since.
static struct {
    float from;
    bool moved;
} held;

void controls::panel(const Pen& pen, const Box& box, bool lit) {
    shadow::draw(pen, box, look::wide, pen.look.resting);
    if (lit) return surface::draw(pen, box);
    pen.fill(box, look::wide, pen.look.edge);
    pen.fill(box.inset(pen.hair()), look::wide - pen.hair(), pen.look.panel);
}

bool controls::press(const Pen& pen, const char* name, const Box& box) {
    ImGui::SetCursorScreenPos(pen.low(box));
    return ImGui::InvisibleButton(name, {pen.high(box).x - pen.low(box).x, pen.high(box).y - pen.low(box).y});
}

void controls::field(const Pen& pen, const Box& box) { pen.fill(box, look::round, pen.look.fill); }

// At most two decimal places, with a real minus sign, which is as wide as a figure and keeps columns straight.
static std::string figure(float value) {
    auto words = std::format("{:.2f}", value);
    words.erase(words.find_last_not_of('0') + 1);
    if (words.back() == '.') words.pop_back();
    if (words == "-0") return "0";
    if (words[0] == '-') words.replace(0, 1, "\u2212");
    return words;
}

// The number that text starts with, or nothing.
static std::optional<float> parse(std::string words) {
    if (words.starts_with("\u2212")) words.replace(0, 3, "-");
    words.erase(0, words.find_first_not_of(" +"));
    float number;
    auto end = words.data() + words.size();
    // It would read "inf" and "nan" as numbers too.
    if (std::from_chars(words.data(), end, number).ec != std::errc() || !std::isfinite(number)) return {};
    return number;
}

static float inside(const Range& range, float number) { return std::clamp(float(std::round(double(number) * 100) / 100), range.least, range.most); }

std::optional<float> controls::number(const Pen& pen, const char* name, const Box& box, float start, float end, float& value, const Range& range) {
    ImGui::PushID(name);
    std::optional<float> was;
    bool lit;
    if (typing::active("words")) lit = ImGui::IsMouseHoveringRect(pen.low(box), pen.high(box));
    else {
        press(pen, "hold", box);
        lit = ImGui::IsItemHovered() || ImGui::IsItemActive();
        if (lit) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if (ImGui::IsItemActivated()) held = {value, false};
        auto& io = ImGui::GetIO();
        float across = (io.MousePos.x - io.MouseClickedPos[0].x) / pen.scale;
        if (ImGui::IsItemActive() && (held.moved || std::abs(across) >= slack)) {
            held.moved = true;
            value = inside(range, held.from + across * range.step);
        }
        if (ImGui::IsItemDeactivated()) {
            if (!held.moved) typing::focus(ImGui::GetID("words"));
            else if (value != held.from) was = held.from;
        }
    }
    pen.fill(box, look::round, mix(pen.look.fill, pen.look.lit, motion::ease(ImGui::GetID("lit"), lit, 150)));

    auto words = figure(value) + range.mark;
    Box room{start, box.y + (box.h - 18) / 2, end - start, 18};
    if (typing::line(pen, "words", box, room, body, pen.look.ink, true, words)) {
        auto typed = parse(words);
        if (typed && inside(range, *typed) != value) was = std::exchange(value, inside(range, *typed));
    }
    if (typing::active("words")) {
        // CSS's outline: two pixels wide, starting one inside the field.
        const Shadow ring[] = {{0, 0, 2, pen.look.accent.line}};
        shadow::draw(pen, box.inset(1), look::round - 1, ring);
    }
    ImGui::PopID();
    return was;
}

void controls::dial(const Pen& pen, float x, float y, float degrees, ImU32 colour) {
    ImVec2 middle{(x + 7) * pen.scale, (y + 7) * pen.scale};
    float turn = degrees * std::numbers::pi_v<float> / 180, thick = 1.5f * pen.scale;
    ImVec2 along{std::sin(turn) * pen.scale, -std::cos(turn) * pen.scale};
    ImU32 faded = (colour & ~IM_COL32_A_MASK) | ImU32(0.4f * 255) << IM_COL32_A_SHIFT;
    // Drawn as paths, since AddCircle and AddLine each move what they're given by half a pixel.
    pen.list->PathArcTo(middle, 5.5f * pen.scale, 0, 2 * std::numbers::pi_v<float>);
    pen.list->PathStroke(faded, thick);
    // The page's hand is 4.5 long with round ends. Dear ImGui's strokes stop square, so it's longer by the ends.
    pen.list->PathLineTo({middle.x - along.x * 0.75f, middle.y - along.y * 0.75f});
    pen.list->PathLineTo({middle.x + along.x * 5.25f, middle.y + along.y * 5.25f});
    pen.list->PathStroke(colour, thick);
}

void controls::segments(const Pen& pen, const char* name, const Box& box, std::span<const char* const> choices, int& chosen) {
    ImGui::PushID(name);
    field(pen, box);
    auto count = float(choices.size());
    float wide = (box.w - 4 - 2 * (count - 1)) / count;
    auto choice = [&](float index) { return Box{box.x + 2 + index * (wide + 2), box.y + 2, wide, box.h - 4}; };
    // Every choice is asked before anything is drawn, as the thumb lies under their words.
    bool lit[8]{};
    for (int index = 0; index < int(choices.size()); index++) {
        if (press(pen, choices[index], choice(float(index)))) chosen = index;
        lit[index] = ImGui::IsItemHovered();
    }
    auto thumb = choice(motion::ease(ImGui::GetID("thumb"), float(chosen), 200, motion::quick));
    shadow::draw(pen, thumb, look::tight, pen.look.thumbShadow);
    pen.fill(thumb, look::tight, pen.look.thumb);
    for (int index = 0; index < int(choices.size()); index++) {
        ImGui::PushID(index);
        auto place = choice(float(index));
        float bright = motion::ease(ImGui::GetID("bright"), index == chosen || lit[index], 150);
        text::draw(pen, body, place.x + (wide - text::width(body, choices[index])) / 2, place.y + 3, 18, mix(pen.look.dim, pen.look.ink, bright), choices[index]);
        ImGui::PopID();
    }
    ImGui::PopID();
}

std::optional<float> controls::slider(const Pen& pen, const char* name, const Box& box, float& value, const Range& range, bool travelling) {
    ImGui::PushID(name);
    std::optional<float> was;
    press(pen, "hold", box);
    bool holding = ImGui::IsItemActive();
    if (holding || ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (ImGui::IsItemActivated()) held.from = value;
    if (holding) {
        float share = std::clamp((ImGui::GetIO().MousePos.x / pen.scale - box.x) / box.w, 0.0f, 1.0f);
        value = inside(range, std::round((range.least + share * (range.most - range.least)) / range.step) * range.step);
    }
    if (ImGui::IsItemDeactivated() && value != held.from) was = held.from;

    float share = (value - range.least) / (range.most - range.least);
    float at = motion::ease(ImGui::GetID("at"), share, holding || travelling ? 0.0f : 200.0f, motion::quick);
    float size = 16 * motion::ease(ImGui::GetID("size"), holding ? 1.12f : 1.0f, 150, motion::quick);
    pen.fill({box.x, box.y + 12, box.w, 4}, 2, pen.look.track);
    pen.fill({box.x, box.y + 12, box.w * at, 4}, 2, pen.look.accent.fill);
    // The knob's middle keeps to the pixels it has at rest while it grows.
    auto loose = pen;
    loose.loose = size != 16;
    Box knob{pen.snap(box.x + box.w * at - 8) / pen.scale + 8 - size / 2, pen.snap(box.y + 6) / pen.scale + 8 - size / 2, size, size};
    shadow::draw(loose, knob, size / 2, look::knobShadow);
    loose.fill(knob, size / 2, look::knob);
    ImGui::PopID();
    return was;
}

void controls::swatch(const Pen& pen, const Box& box, ImU32 colour) {
    const Shadow ring[] = {{0, 0, 1, pen.look.ring, true}};
    pen.fill(box, look::round, colour);
    shadow::draw(pen, box, look::round, ring);
}

void controls::dot(const Pen& pen, float x, float y, float size, ImU32 colour) {
    // At 150% a dot's top falls halfway between two pixels, and there a browser goes up where `snap` goes down.
    pen.fill({x, y - 1 / 32.0f, size, size}, size / 2, colour);
}

float controls::key(const Pen& pen, float end, float y, ImU32 line, ImU32 colour, Style style, const std::string& words) {
    float letters = text::width(style, words), wide = std::max(18.0f, letters + 8);
    Box box{end - wide, y, wide, 18};
    const Shadow edge[] = {{0, 0, 1, line, true}};
    shadow::draw(pen, box, 5, edge);
    text::draw(pen, style, box.x + (wide - letters) / 2, y + 1, 16, colour, words);
    return box.x;
}

void controls::button(const Pen& pen, const Box& box, const char* mark, const std::string& words) {
    pen.fill(box, look::round, pen.look.fill);
    float start = box.x + (box.w - 14 - 6 - text::width(body, words)) / 2;
    icon::draw(pen, mark, start, box.y + 7, 14, pen.look.dim);
    text::draw(pen, body, start + 20, box.y + 5, 18, pen.look.dim, words);
}
