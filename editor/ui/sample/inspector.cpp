// The inspector's words stand where prototypes/editor has them in a window 1920 wide, which is how
// tests/editor/compare.ps1 can weigh ours against the page's. Only the lamp's name is lower.
#include "ui/controls/hex.h"
#include "ui/controls/number.h"
#include "ui/controls/picker.h"
#include "ui/controls/segments.h"
#include "ui/controls/slider.h"
#include "ui/controls/swatch.h"
#include "ui/controls/toggle.h"
#include "ui/controls/words.h"
#include "ui/icon.h"
#include "ui/look.h"
#include "ui/motion.h"
#include "ui/popup.h"
#include "ui/sample/parts.h"
#include "ui/sample/shapes.h"
#include "ui/shadow.h"
#include "ui/text.h"
#include "ui/typing.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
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

// From the panel's side to the field with the lamp's name, which leaves the word where the page has
// it. Then the space between that field and the button after it. Its ring stands 6 pixels from the
// picture, which leaves the word some room inside it, and 8 from the button's icon.
constexpr float named = 63;
constexpr float kept = 7;

// The space between a letter or a dial and the number it's for.
constexpr float before = 6;

// A dial's width, how thick its lines are, and how much of its circle shows.
constexpr float dialWide = 14;
constexpr float dialLine = 1.5f;
constexpr float faded = 0.4f;

// How far a dial's hand goes from the middle. The page's is 4.5 with round ends, and Dear ImGui
// stops a line square, so ours is longer by the ends.
constexpr float hand = 5.25f;
constexpr float tail = 0.75f;

// The space between a slider and its field, and from the top of the lumens to the note under them
// and to the row after it.
constexpr float clear = 16;
constexpr float noted = 34;
constexpr float past = 60;

// What the lamp's numbers measure, from the prototype's scene.js and inspector.js.
static const Measure metres;
static const Measure factor;
static const Measure degrees{.step = 1, .mark = "°"};
static const Measure lumens{.step = 5, .least = 0, .most = 1600, .unit = "lm"};


// An angle as the hand of a small clock, which points up at nought.
static void dial(const Pen& pen, float x, float y, double angle, ImU32 colour) {
    ImVec2 middle{(x + dialWide / 2) * pen.scale, (y + dialWide / 2) * pen.scale};
    float turn = float(angle * std::numbers::pi / 180);
    ImVec2 along{std::sin(turn) * pen.scale, -std::cos(turn) * pen.scale};

    ImVec4 pale = ImGui::ColorConvertU32ToFloat4(colour);
    pale.w *= faded;
    float radius = (dialWide - 2 * dialLine) / 2;
    float thick = dialLine * pen.scale;

    // Drawn as paths, since AddCircle and AddLine each move what they're given by half a pixel.
    pen.list->PathArcTo(middle, radius * pen.scale, 0, 2 * std::numbers::pi_v<float>);
    pen.list->PathStroke(ImGui::ColorConvertFloat4ToU32(pale), thick);
    pen.list->PathLineTo({middle.x - along.x * tail, middle.y - along.y * tail});
    pen.list->PathLineTo({middle.x + along.x * hand, middle.y + along.y * hand});
    pen.list->PathStroke(colour, thick);
}


// Who the lumens are put down to. A drag that comes back to where it began has changed nothing, so
// it's whoever set them before.
static const sample::Credit& credit(const sample::Lamp& lamp) {
    bool returned = lamp.lumens == lamp.credit.was;

    return returned ? lamp.before : lamp.credit;
}


// The value a change comes to. The sheet stands in for the hub, which will refuse a number that's
// out of its range, and it holds the number inside as the page does.
static double held(const Change& change, const Measure& measure) { return std::clamp(change.value, measure.least, measure.most); }


// Sets the lumens as a person has changed them, and notes that they did.
static void set(sample::Lamp& lamp, const Change& change, const std::string& time) {
    double value = held(change, lumens);
    if (value == lamp.lumens) {
        return;
    }

    if (change.first) {
        lamp.before = credit(lamp);
        lamp.credit = {"You", time, lamp.lumens};
        lamp.steps++;
    }

    lamp.lumens = value;
    lamp.credit.time = time;
}


// Gives the lamp a name that somebody typed. Spaces round it go, as the page has it, and a name
// that's empty leaves the old one, or there'd be nothing in the panel to click on.
static void rename(sample::Lamp& lamp, const std::string& words) {
    size_t first = words.find_first_not_of(' ');
    if (first == std::string::npos) {
        return;
    }

    std::string name = words.substr(first, words.find_last_not_of(' ') + 1 - first);
    if (name != lamp.name) {
        lamp.name = name;
        lamp.steps++;
    }
}


// The line round a small picture.
static void ring(const Pen& pen, const Box& box) {
    const Shadow line[] = {{0, 0, 1, pen.look.ring, true}};
    shadow::draw(pen, box, look::round, line);
}


void sample::inspector(const Pen& pen, const Box& box, const Box& view, ImTextureID picture, Lamp& lamp, const std::string& time) {
    panel(pen, box, view);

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
    // One of the lamp's plain numbers, after something this wide.
    auto number = [&](const char* name, const Box& place, float across, double& value, const Measure& measure) {
        if (auto change = number::draw(pen, name, place, across + before, value, measure)) {
            value = held(*change, measure);
            lamp.steps += change->first;
        }
    };
    auto name = [&](const char* words, float top) { text::draw(pen, fine, left, top + drop, normalLine, pen.look.dim, words); };

    Box small{left, box.y + 16, portrait, portrait};
    ImVec2 from{candle.x / roomWide, candle.y / roomTall};
    ImVec2 to{candle.right() / roomWide, candle.bottom() / roomTall};
    pen.list->AddImageRounded(picture, pen.low(small), pen.high(small), from, to, IM_COL32_WHITE, look::round * pen.scale);
    ring(pen, small);

    // In the middle of the picture. The page has it higher, with the lamp's ID under it.
    float copy = end - tool - 6;
    Box called{left + named, small.y + (portrait - field) / 2, copy - kept - left - named, field};
    if (auto words = words::draw(pen, "name", called, title, lamp.name)) {
        rename(lamp, *words);
    }
    icon::draw(pen, "copy", copy, box.y + 36, tool, pen.look.dim);

    float top = section("Transform", box.y + 88);
    name("Position", top);
    constexpr const char* axes[] = {"X", "Y", "Z"};
    constexpr const char* places[] = {"place x", "place y", "place z"};
    constexpr const char* turns[] = {"turn x", "turn y", "turn z"};

    for (size_t axis = 0; axis < lamp.position.size(); axis++) {
        Box each{start + float(axis) * (third + apart), top, third, field};
        number(places[axis], each, text::width(fineStrong, axes[axis]), lamp.position[axis], metres);
        text::draw(pen, fineStrong, each.x + inside, top + drop, normalLine, pen.look.axes[axis], axes[axis]);
    }

    top += step;
    name("Rotation", top);
    for (size_t axis = 0; axis < lamp.rotation.size(); axis++) {
        Box each{start + float(axis) * (third + apart), top, third, field};
        number(turns[axis], each, dialWide, lamp.rotation[axis], degrees);
        float centred = each.y + (field - dialWide) / 2;
        dial(pen, each.x + inside, centred, lamp.rotation[axis], pen.look.axes[axis]);
    }

    top += step;
    name("Scale", top);
    // In full ink, as the page has it while the three axes are held together.
    icon::draw(pen, "link-simple-horizontal", start - mark - 11, top + 7, mark, pen.look.ink);
    float letters = text::width(fineBold, "X") + text::width(fineBold, "Y") + text::width(fineBold, "Z");
    number("scale", {start, top, wide, field}, letters, lamp.scale, factor);

    float letter = start + inside;
    for (int axis = 0; axis < 3; axis++) {
        text::draw(pen, fineBold, letter, top + drop, normalLine, pen.look.axes[axis], axes[axis]);
        letter += text::width(fineBold, axes[axis]);
    }

    top = section("Light", top + step + 4);
    name("Kind", top);
    constexpr const char* kinds[] = {"Point", "Spot", "Sun"};
    auto kind = segments::draw(pen, "kind", {start, top, wide, field}, kinds, lamp.kind);
    if (kind && *kind != lamp.kind) {
        lamp.kind = *kind;
        lamp.steps++;
    }

    top += step;
    name("Colour", top);
    Box patch{start, top, field, field};
    if (swatch::draw(pen, "patch", patch, lamp.colour, popup::shown(picker::name))) {
        popup::open(picker::name, patch);
    }
    float after = field + apart;
    Box code{start + after, top, wide - after, field};
    if (auto written = hex::draw(pen, "hex", code, lamp.colour)) {
        lamp.colour = *written;
        lamp.steps++;
    }

    top += step;
    name("Lumens", top);
    Box along{start, top, wide - third - clear, field};
    if (auto change = slider::draw(pen, "lumens slider", along, lamp.lumens, lumens)) {
        set(lamp, *change, time);
    }
    Box figures{end - third, top, third, field};
    if (auto change = number::draw(pen, "lumens", figures, 0, lamp.lumens, lumens)) {
        set(lamp, *change, time);
    }

    const Credit& last = credit(lamp);
    std::string was = number::written(last.was);
    std::string note = last.maker + " set this at " + last.time + ". It was " + was + ".";
    text::draw(pen, fine, start, top + noted, littleLine, pen.look.faint, note);

    top += past;
    name("Shadows", top);
    float centred = top + (field - toggle::height) / 2;
    if (auto on = toggle::draw(pen, "shadows", start, centred, lamp.shadows)) {
        lamp.shadows = *on;
        lamp.steps++;
    }

    // A plus and the words after it, with the two together in the middle.
    Box button{left, top + step + clear, end - left, field};
    const char* words = "Add component";
    float plus = mark + 6;
    float first = button.x + (button.w - text::width(body, words) - plus) / 2;

    bool pressed = control::press(pen, "add", button);
    // Its popup opens with the caret in a line, so what's typed before the button is let go is for
    // that line. It would be dropped otherwise, as it is in a drag.
    if (ImGui::IsItemActive()) {
        typing::expect();
    }

    float brightness = motion::ease(ImGui::GetID("add lit"), ImGui::IsItemHovered(), look::fade);
    ImU32 colour = control::mix(pen.look.dim, pen.look.ink, brightness);

    pen.fill(button, look::round, control::mix(pen.look.fill, pen.look.lit, brightness));
    icon::draw(pen, "plus", first, button.y + 7, mark, colour);
    text::draw(pen, body, first + plus, button.y + drop, normalLine, colour, words);

    if (pressed) {
        popup::open("components", button);
    }
}

} // namespace orrery::ui
