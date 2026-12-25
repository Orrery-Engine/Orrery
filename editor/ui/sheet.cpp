// Every size and weight on each surface, and beside them the inspector's own words. Those stand
// where prototypes/editor has them in a window 1920 wide, which is how tests/editor/compare.ps1 can
// weigh ours against the page's.
#include "ui/sheet.h"

#include "ui/look.h"
#include "ui/text.h"

#include <span>
#include <string>

namespace orrery::ui {

// The height of the frame's top bar, and of the header a panel opens with.
constexpr float bar = 44;
constexpr float header = 44;

// The line height of each size, as the page has them.
constexpr float littleLine = 16;
constexpr float normalLine = 18;
constexpr float largeLine = 22;

// The table of styles: the column that names them, and the rows on a surface and under it.
constexpr float names = 84;
constexpr float row = 32;
constexpr float letters = 28;

// The inspector's width and height, and the height of its fields and the step from one to the next.
constexpr float inspectorWide = 360;
constexpr float inspectorTall = 472;
constexpr float field = 28;
constexpr float step = 36;

// From the inspector's left side to its fields, the space between two of them, and from the edge of
// a field to what's written in it.
constexpr float column = 84;
constexpr float apart = 4;
constexpr float inside = 8;

// From the top of a field to its line of text.
constexpr float drop = 5;


// A style, and what the sheet calls it.
struct Sample {
    Style style;
    const char* name;
};

constexpr Sample samples[] = {
    {title, "17 strong"}, {typed, "17"},      {strong, "13 strong"}, {body, "13"},
    {fineBold, "12 bold"}, {fineStrong, "12 strong"}, {fine, "12"},
};

constexpr const char* every =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz 0123456789 −.,:#°";


// A panel's face and the line round it.
static void panel(const Pen& pen, const Box& box) {
    pen.fill(box, look::wide, pen.look.edge);
    pen.fill(box.inset(pen.hair()), look::wide - pen.hair(), pen.look.panel);
}


// Three words side by side in each style, in the three greys, on one surface.
static void surface(const Pen& pen, const Box& box, const char* name, ImU32 colour) {
    text::draw(pen, fine, box.x + look::side, box.y - littleLine - inside, littleLine,
               pen.look.faint, name);
    pen.fill(box, look::round, colour);

    float third = (box.w - look::side) / 3;
    float left = box.x + look::side;
    float top = box.y + inside;

    for (const Sample& sample : samples) {
        text::draw(pen, sample.style, left, top, row, pen.look.ink, "Lamp");
        text::draw(pen, sample.style, left + third, top, row, pen.look.dim, "Crate");
        text::draw(pen, sample.style, left + 2 * third, top, row, pen.look.faint, "Door");
        top += row;
    }
}


// Every size and weight, in the three greys on the three surfaces, and then every letter.
static void styles(const Pen& pen, const Box& box) {
    panel(pen, box);
    text::draw(pen, strong, box.x + look::side, box.y, header, pen.look.ink, "Letters");

    float left = box.x + look::side;
    float start = left + names;
    float wide = (box.right() - look::side - start - 2 * look::gap) / 3;
    float top = box.y + header + littleLine + inside;
    float tall = std::size(samples) * row + 2 * inside;

    surface(pen, {start, top, wide, tall}, "Backdrop", pen.look.backdrop);
    surface(pen, {start + wide + look::gap, top, wide, tall}, "Panel", pen.look.panel);
    surface(pen, {start + 2 * (wide + look::gap), top, wide, tall}, "Raised", pen.look.raised);

    float line = top + inside;
    for (const Sample& sample : samples) {
        text::draw(pen, fine, left, line, row, pen.look.dim, sample.name);
        line += row;
    }

    line = top + tall + look::side;
    for (const Sample& sample : samples) {
        text::draw(pen, fine, left, line, letters, pen.look.dim, sample.name);
        text::draw(pen, sample.style, start + look::side, line, letters, pen.look.ink, every);
        line += letters;
    }
}


// A field with a value at its right side.
static void value(const Pen& pen, const Box& box, const std::string& words) {
    pen.fill(box, look::round, pen.look.fill);

    float left = box.right() - inside - text::width(body, words);
    text::draw(pen, body, left, box.y + drop, normalLine, pen.look.ink, words);
}


// The words of the prototype's inspector, with its Lamp selected.
static void inspector(const Pen& pen, const Box& box) {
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
        return top + hair + 40;
    };
    auto name = [&](const char* words, float top) {
        text::draw(pen, fine, left, top + drop, normalLine, pen.look.dim, words);
    };

    // The page has a picture of the lamp here.
    pen.fill({left, box.y + 16, 56, 56}, look::round, pen.look.fill);
    text::draw(pen, title, left + 68, box.y + 23, largeLine, pen.look.ink, "Lamp");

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
    value(pen, {start, top, wide, field}, "FFB866");

    top += step;
    name("Lumens", top);
    value(pen, {start, top, wide, field}, "450");
    text::draw(pen, fine, start, top + 34, littleLine, pen.look.faint,
               "Otis set this at 14:32:07. It was 300.");

    // The page has a plus here, 14 across with 6 after it, and centres the two together.
    Box button{left, top + 76, end - left, field};
    const char* words = "Add component";
    float centred = button.x + (button.w - text::width(body, words) + 20) / 2;
    pen.fill(button, look::round, pen.look.fill);
    text::draw(pen, body, centred, button.y + drop, normalLine, pen.look.dim, words);
}


Result<Sheet> sheet::open(Drawing&) {
    return Sheet{};
}


bool sheet::draw(const Pen& pen, float width, float height, Sheet& sheet) {
    pen.fill({0, 0, width, height}, 0, pen.look.backdrop);
    text::draw(pen, strong, look::side, 0, bar, pen.look.ink, "Orrery");

    float beside = width - look::gap - inspectorWide;
    inspector(pen, {beside, bar, inspectorWide, inspectorTall + 2 * pen.hair()});

    float under = bar + header + littleLine + inside;
    float tall = under + std::size(samples) * (row + letters) + 2 * inside + 2 * look::side - bar;
    styles(pen, {look::gap, bar, beside - 2 * look::gap, tall});

    return sheet.moving;
}

} // namespace orrery::ui
