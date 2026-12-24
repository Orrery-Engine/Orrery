#include "controls.h"
#include "icon.h"
#include "look.h"
#include <numbers>

void controls::panel(const Pen& pen, const Box& box) {
    shadow::draw(pen, box, look::wide, pen.look.resting);
    pen.fill(box, look::wide, pen.look.edge);
    pen.fill(box.inset(pen.hair()), look::wide - pen.hair(), pen.look.panel);
}

void controls::field(const Pen& pen, const Box& box) { pen.fill(box, look::round, pen.look.fill); }

float controls::right(const Pen& pen, const Box& field, float end, Style style, ImU32 colour, const std::string& words) {
    float start = end - text::width(style, words);
    text::draw(pen, style, start, field.y + (field.h - 18) / 2, 18, colour, words);
    return start;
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

void controls::segments(const Pen& pen, const Box& box, std::span<const char* const> choices, int chosen) {
    field(pen, box);
    auto count = float(choices.size());
    float wide = (box.w - 4 - 2 * (count - 1)) / count;
    for (int index = 0; index < int(choices.size()); index++) {
        Box choice{box.x + 2 + index * (wide + 2), box.y + 2, wide, box.h - 4};
        if (index == chosen) {
            shadow::draw(pen, choice, look::tight, pen.look.thumbShadow);
            pen.fill(choice, look::tight, pen.look.thumb);
        }
        float start = choice.x + (choice.w - text::width(body, choices[index])) / 2;
        text::draw(pen, body, start, choice.y + 3, 18, index == chosen ? pen.look.ink : pen.look.dim, choices[index]);
    }
}

void controls::slider(const Pen& pen, const Box& box, float at) {
    float middle = box.x + box.w * at;
    pen.fill({box.x, box.y + 12, box.w, 4}, 2, pen.look.track);
    pen.fill({box.x, box.y + 12, box.w * at, 4}, 2, pen.look.accent.fill);
    Box knob{middle - 8, box.y + 6, 16, 16};
    shadow::draw(pen, knob, 8, look::knobShadow);
    pen.fill(knob, 8, look::knob);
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
