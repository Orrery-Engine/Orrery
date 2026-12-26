// The colour picker: a square of every strength and brightness of one hue, and a strip of the hues
// under it.
#include "ui/controls/picker.h"

#include "ui/controls/swatch.h"
#include "ui/look.h"
#include "ui/popup.h"
#include "ui/shadow.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace orrery::ui {

// The space round what's in the popup, and how wide that is.
constexpr float padding = 12;
constexpr float wide = 208;

// The heights of the square and the strip, the space between them and the space under the strip.
constexpr float squareTall = 136;
constexpr float stripTall = 12;
constexpr float between = 12;
constexpr float under = 2;

// How wide a marker is, inside its white line.
constexpr float marker = 14;

// Degrees in the strip, and how many runs from one colour to the next it's drawn in. They meet every
// 60 degrees, where a hue has its corners.
constexpr double circle = 360;
constexpr int runs = 6;

// A quarter of a turn.
constexpr float quarter = std::numbers::pi_v<float> / 2;


namespace {

enum class Hold { none, held, dropped };


// What the picker keeps between frames. There's one popup at a time, so there's never a second.
struct Picking {
    bool open = false;
    bool given = false; // whether any change has been given back since it opened
    Tint tint;          // where the markers are, which a grey can't say
    Colour last{};      // what was given back last, or else what the colour was at the press

    // As they were at the press, for Esc.
    Tint before;
    Colour original{};
};

} // namespace

static Picking picking;


Tint picker::aimed(const Box& square, ImVec2 pointer, double hue) {
    double across = double(pointer.x - square.x) / square.w;
    double down = double(pointer.y - square.y) / square.h;

    return {hue, std::clamp(across, 0.0, 1.0), 1 - std::clamp(down, 0.0, 1.0)};
}


double picker::hue(const Box& strip, float across) {
    double share = double(across - strip.x) / strip.w;

    return std::clamp(share, 0.0, 1.0) * circle;
}


// Colours the shapes that a list has gained since it had this many corners, from one colour at the
// start to another at the end. They have to have been drawn white. Each triangle's colours are mixed
// from its corners, and that's exact here, as they change evenly along one line.
static void blend(ImDrawList& list, int since, ImVec2 start, ImVec2 end, ImU32 from, ImU32 to) {
    ImVec2 way{end.x - start.x, end.y - start.y};
    float length = way.x * way.x + way.y * way.y;

    for (int index = since; index < list.VtxBuffer.Size; index++) {
        ImDrawVert& corner = list.VtxBuffer[index];
        float along = ((corner.pos.x - start.x) * way.x + (corner.pos.y - start.y) * way.y) / length;
        ImU32 mixed = control::mix(from, to, std::clamp(along, 0.0f, 1.0f));

        // A soft edge is made of corners that don't show, and they still mustn't.
        ImVec4 colour = ImGui::ColorConvertU32ToFloat4(mixed);
        colour.w *= ImGui::ColorConvertU32ToFloat4(corner.col).w;
        corner.col = ImGui::ColorConvertFloat4ToU32(colour);
    }
}


// Draws every strength and brightness of a hue. It's white to the hue and then clear to black over
// it, as the page has it. One fill with a colour at each of its four corners would be split into two
// triangles that don't agree, and the join shows from corner to corner.
static void shades(const Pen& pen, const Box& box, double hue) {
    ImVec2 low = pen.low(box);
    ImVec2 high = pen.high(box);
    ImU32 full = swatch::paint(colour::mixed({hue, 1, 1}));

    int since = pen.list->VtxBuffer.Size;
    pen.fill(box, look::round, IM_COL32_WHITE);
    blend(*pen.list, since, low, {high.x, low.y}, IM_COL32_WHITE, full);

    since = pen.list->VtxBuffer.Size;
    pen.fill(box, look::round, IM_COL32_WHITE);
    blend(*pen.list, since, low, {low.x, high.y}, IM_COL32_BLACK_TRANS, IM_COL32_BLACK);

    shadow::draw(pen, box, look::round, look::shadeEdge);
}


// Draws the strip of hues with its round ends.
static void hues(const Pen& pen, const Box& box) {
    ImDrawList& list = *pen.list;
    ImVec2 low = pen.low(box);
    ImVec2 high = pen.high(box);
    float width = high.x - low.x;
    float radius = (high.y - low.y) / 2;
    float middle = low.y + radius;

    auto shade = [&](float x) {
        double share = double(x - low.x) / width;
        return swatch::paint(colour::mixed({share * circle, 1, 1}));
    };

    // The ends have soft edges and what's between them hasn't, so they meet on whole pixels or a
    // line would show. Dear ImGui's own round corners stop a pixel short of a half circle.
    float first = std::floor(low.x + radius) + 1;
    float last = std::ceil(high.x - radius) - 1;

    int since = list.VtxBuffer.Size;
    list.PathArcTo({low.x + radius, middle}, radius, quarter, 3 * quarter);
    list.PathLineTo({first, low.y});
    list.PathLineTo({first, high.y});
    list.PathFillConvex(IM_COL32_WHITE);
    blend(list, since, low, {first, low.y}, shade(low.x), shade(first));

    since = list.VtxBuffer.Size;
    list.PathArcTo({high.x - radius, middle}, radius, -quarter, quarter);
    list.PathLineTo({last, high.y});
    list.PathLineTo({last, low.y});
    list.PathFillConvex(IM_COL32_WHITE);
    blend(list, since, {last, low.y}, {high.x, low.y}, shade(last), shade(high.x));

    float each = width / float(runs);
    for (int run = 0; run < runs; run++) {
        float left = std::max(first, low.x + each * float(run));
        float right = std::min(last, low.x + each * float(run + 1));
        ImU32 from = shade(left);
        ImU32 to = shade(right);

        list.AddRectFilledMultiColor({left, low.y}, {right, high.y}, from, to, to, from);
    }
}


// Where a marker sits in an area, at this share of the way across and down.
static Box marked(const Box& area, double across, double down) {
    float x = area.x + area.w * float(across);
    float y = area.y + area.h * float(down);

    return {x - marker / 2, y - marker / 2, marker, marker};
}


// Takes presses on the square or the strip, and gives back whether the pointer has hold of it.
static Hold hold(const Pen& pen, const char* name, const Box& area, const Colour& colour) {
    control::press(pen, name, area);

    if (ImGui::IsItemActivated()) {
        picking.before = picking.tint;
        picking.original = colour;
        picking.last = colour;
    }
    if (!ImGui::IsItemActive()) {
        return Hold::none;
    }

    return control::dropped() ? Hold::dropped : Hold::held;
}


std::optional<ColourChange> picker::draw(const Pen& pen, const Box& window, const Colour& colour) {
    // Asked of the popup and not of the pane, as one that's opened again on its way out never lost
    // its pane.
    bool open = popup::shown(name);
    if (open && !picking.open) {
        picking = {};
    }
    picking.open = open;

    float tall = squareTall + between + stripTall + under;
    auto pane = popup::begin(pen, name, wide, tall, padding, window);
    if (!pane) {
        return std::nullopt;
    }

    ImGui::PushID(name);
    picking.tint = colour::tint(colour, picking.tint);

    const Pen& grown = pane->pen;
    Box square{pane->box.x, pane->box.y, pane->box.w, squareTall};
    Box strip{square.x, square.bottom() + between, square.w, stripTall};
    ImVec2 pointer = ImGui::GetIO().MousePos;
    pointer = {pointer.x / grown.scale, pointer.y / grown.scale};

    Hold shading = hold(grown, "square", square, colour);
    Hold turning = hold(grown, "strip", strip, colour);
    std::optional<Colour> wanted;

    if (shading == Hold::held) {
        picking.tint = aimed(square, pointer, picking.tint.hue);
        wanted = colour::mixed(picking.tint);
    } else if (turning == Hold::held) {
        picking.tint.hue = hue(strip, pointer.x);
        wanted = colour::mixed(picking.tint);
    } else if (shading == Hold::dropped || turning == Hold::dropped) {
        picking.tint = picking.before;
        wanted = picking.original;
    }

    // Compared with the last one given and not with what's shown, as that can come back late.
    std::optional<ColourChange> change;
    if (wanted && *wanted != picking.last) {
        change = ColourChange{*wanted, !picking.given};
        picking.last = *wanted;
        picking.given = true;
    }

    const Tint& tint = picking.tint;
    shades(grown, square, tint.hue);
    shadow::draw(grown, marked(square, tint.strength, 1 - tint.bright), marker / 2, look::markerShadow);

    hues(grown, strip);
    Box ring = marked(strip, tint.hue / circle, 0.5);
    ImVec2 low = grown.low(ring);
    ImVec2 high = grown.high(ring);
    shadow::draw(grown, ring, marker / 2, look::markerShadow);
    ImU32 full = swatch::paint(colour::mixed({tint.hue, 1, 1}));
    grown.list->AddCircleFilled({(low.x + high.x) / 2, (low.y + high.y) / 2}, (high.x - low.x) / 2, full);

    ImGui::PopID();
    popup::end();
    return change;
}

} // namespace orrery::ui
