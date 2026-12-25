// The picture covers the view whatever shape the view is, as viewport.css has it.
#include "ui/look.h"
#include "ui/sample/parts.h"
#include "ui/shadow.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>

namespace orrery::ui {

// The picture's shape. It runs a few pixels past the view, as the page's does.
constexpr float shape = 16 / 9.0f;
constexpr float past = 4;

// How much wider than the view it is at the least, which leaves it room to drift in.
constexpr float spare = 1.15f;

// How much of what's cut off is cut from the left. The page cuts more from the right, where the
// room is dark. It drifts this much to either side of that, there and back in this many seconds.
constexpr double cut = 0.3;
constexpr double drift = 0.25;
constexpr double period = 16;


// A box with round corners, coloured from its top to its foot. It's filled a band at a time, as
// Dear ImGui shades between two colours. The first band and the last are taller than the corners
// are round.
static void shade(const Pen& pen, const Box& box, float radius, std::span<const Stop> stops) {
    auto place = [&](const Stop& stop) { return box.h * stop.share + stop.further; };
    ImDrawList& list = *pen.list;

    for (size_t index = 1; index < stops.size(); index++) {
        const Stop& over = stops[index - 1];
        const Stop& under = stops[index];
        Box band{box.x, box.y + place(over), box.w, place(under) - place(over)};
        ImVec2 low = pen.low(band);
        ImVec2 high = pen.high(band);

        ImDrawFlags corners = ImDrawFlags_RoundCornersNone;
        if (index == 1) {
            corners = ImDrawFlags_RoundCornersTop;
        } else if (index == stops.size() - 1) {
            corners = ImDrawFlags_RoundCornersBottom;
        }

        int first = list.VtxBuffer.Size;
        list.AddRectFilled(low, high, IM_COL32_WHITE, radius * pen.scale, corners);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(&list, first, list.VtxBuffer.Size, low,
                                                      {low.x, high.y}, over.colour, under.colour);
    }
}


void sample::room(const Pen& pen, const Box& box, ImTextureID picture, double along) {
    float width = std::max(box.w * spare, box.h * shape + past);
    float height = width / shape;

    double turned = 2 * std::numbers::pi * along / period;
    auto side = float(cut + drift * std::sin(turned));

    // Where the view lies in the picture, which is 1 across and 1 down. The view stays on whole
    // pixels and the picture moves by any part of one, or it would shake as it drifts.
    ImVec2 from{(width - box.w) * side / width, (height - box.h) / 2 / height};
    ImVec2 to{from.x + box.w / width, from.y + box.h / height};
    float round = look::wide * pen.scale;

    float thick = pen.look.wall.empty() ? 0 : look::thick;
    Box hole = box.inset(-thick);
    shadow::draw(pen, hole, look::wide + thick, pen.look.well);
    shade(pen, hole, look::wide + thick, pen.look.wall);

    pen.list->AddImageRounded(picture, pen.low(box), pen.high(box), from, to, IM_COL32_WHITE,
                              round);
    shadow::draw(pen, box, look::wide, look::viewEdge);
}

} // namespace orrery::ui
