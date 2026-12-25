// The inspector's words stand where prototypes/editor has them in a window 1920 wide, which is how
// tests/editor/compare.ps1 can weigh ours against the page's. Only the lamp's name is lower.
#include "ui/icon.h"
#include "ui/look.h"
#include "ui/sample/parts.h"
#include "ui/sample/shapes.h"
#include "ui/shadow.h"
#include "ui/text.h"

#include <string>

namespace orrery::ui {

// The line height of the two smaller sizes, as the page has them.
constexpr float littleLine = 16;
constexpr float normalLine = 18;

// The height of a field, and the step from one to the next.
constexpr float field = 28;
constexpr float step = 36;

// From the panel's side to its fields, the space between two of them, and from the edge of a field
// to what's written in it.
constexpr float column = 84;
constexpr float apart = 4;
constexpr float inside = 8;

// From the top of a field to its line of text.
constexpr float drop = 5;

// The icons' sizes: one that's pressed, one beside a word, and the arrow that folds a section.
constexpr float tool = 16;
constexpr float mark = 14;
constexpr float fold = 12;

// The picture of the lamp, and the square of the room's picture that has it, in that picture's
// pixels. It's the tall candle on the table.
constexpr float portrait = 56;
constexpr float roomWide = 1600;
constexpr float roomTall = 900;
constexpr Box candle{608, 695, 120, 120};

// The lamp's own colour.
constexpr ImU32 flame = paint(0xffb866);


// A field with a value at its right side.
static void value(const Pen& pen, const Box& box, const std::string& words) {
    pen.fill(box, look::round, pen.look.fill);

    float left = box.right() - inside - text::width(body, words);
    text::draw(pen, body, left, box.y + drop, normalLine, pen.look.ink, words);
}


// The line round a small picture or a patch of colour.
static void ring(const Pen& pen, const Box& box) {
    const Shadow line[] = {{0, 0, 1, pen.look.ring, true}};
    shadow::draw(pen, box, look::round, line);
}


void sample::inspector(const Pen& pen, const Box& box, ImTextureID picture) {
    panel(pen, box);

    float left = box.x + look::side;
    float end = box.right() - look::side;
    float start = left + column;
    float wide = end - start;
    float third = (wide - 2 * apart) / 3;

    // Gives back where the section's first field goes.
    auto section = [&](const char* words, float top) {
        float hair = pen.hair();
        // Kept off the panel's own line, or it would show through it at both ends.
        pen.fill({box.x + hair, top, box.w - 2 * hair, hair}, 0, pen.look.line);
        text::draw(pen, strong, left, top + hair + 13, normalLine, pen.look.ink, words);
        icon::draw(pen, "caret-down", end - fold - 2, top + hair + 16, fold, pen.look.faint);
        return top + hair + 40;
    };
    auto name = [&](const char* words, float top) {
        text::draw(pen, fine, left, top + drop, normalLine, pen.look.dim, words);
    };

    Box small{left, box.y + 16, portrait, portrait};
    ImVec2 from{candle.x / roomWide, candle.y / roomTall};
    ImVec2 to{candle.right() / roomWide, candle.bottom() / roomTall};
    pen.list->AddImageRounded(picture, pen.low(small), pen.high(small), from, to, IM_COL32_WHITE,
                              look::round * pen.scale);
    ring(pen, small);
    // In the middle of the picture. The page has it higher, with the lamp's ID under it.
    text::draw(pen, title, left + 68, small.y, portrait, pen.look.ink, "Lamp");
    icon::draw(pen, "copy", end - tool - 6, box.y + 36, tool, pen.look.dim);

    float top = section("Transform", box.y + 88);
    name("Position", top);
    constexpr const char* axes[] = {"X", "Y", "Z"};
    constexpr const char* places[] = {"−0.42", "0.98", "1.22"};

    for (int axis = 0; axis < 3; axis++) {
        Box each{start + float(axis) * (third + apart), top, third, field};
        value(pen, each, places[axis]);
        text::draw(pen, fineStrong, each.x + inside, top + drop, normalLine, pen.look.axes[axis],
                   axes[axis]);
    }

    top += step;
    name("Rotation", top);
    for (int axis = 0; axis < 3; axis++) {
        value(pen, {start + float(axis) * (third + apart), top, third, field}, "0°");
    }

    top += step;
    name("Scale", top);
    // In full ink, as the page has it while the three axes are held together.
    icon::draw(pen, "link-simple-horizontal", start - mark - 11, top + 7, mark, pen.look.ink);
    value(pen, {start, top, wide, field}, "1");

    float letter = start + inside;
    for (int axis = 0; axis < 3; axis++) {
        text::draw(pen, fineBold, letter, top + drop, normalLine, pen.look.axes[axis], axes[axis]);
        letter += text::width(fineBold, axes[axis]);
    }

    top = section("Light", top + step + 4);
    name("Kind", top);
    value(pen, {start, top, wide, field}, "Point");

    top += step;
    name("Colour", top);
    Box swatch{start, top, field, field};
    float after = field + apart;
    pen.fill(swatch, look::round, flame);
    ring(pen, swatch);
    value(pen, {start + after, top, wide - after, field}, "FFB866");

    top += step;
    name("Lumens", top);
    value(pen, {start, top, wide, field}, "450");
    text::draw(pen, fine, start, top + 34, littleLine, pen.look.faint,
               "Otis set this at 14:32:07. It was 300.");

    // A plus and the words after it, with the two together in the middle.
    Box button{left, top + 76, end - left, field};
    const char* words = "Add component";
    float before = mark + 6;
    float centred = button.x + (button.w - text::width(body, words) - before) / 2;
    pen.fill(button, look::round, pen.look.fill);
    icon::draw(pen, "plus", centred, button.y + 7, mark, pen.look.dim);
    text::draw(pen, body, centred + before, button.y + drop, normalLine, pen.look.dim, words);
}

} // namespace orrery::ui
