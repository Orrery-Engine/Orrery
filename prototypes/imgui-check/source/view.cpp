#include "view.h"
#include "look.h"
#include <algorithm>
#include <imgui_internal.h>

// In a bright room the view is a deep window, and what says so is the thickness of the wall it's cut through: in shade under the
// top, and catching the daylight along the sill.
static void wall(const Pen& pen, const Box& box) {
    static constexpr Shadow round[] = {{1, 0, 0, paint(0xffffff)}, {0, 0, 0.5f, paint(0x141428, 0.16f)}};
    shadow::draw(pen, box, look::wide + 3, round);

    // Three runs of colour, one under the other, so every corner of a shape stands where one of the colours is exact.
    auto low = pen.low(box), high = pen.high(box);
    float shade = low.y + pen.snap(24), sill = std::round(low.y + (high.y - low.y) * 0.6f), corner = (look::wide + 3) * pen.scale;
    auto run = [&](float top, float bottom, unsigned from, unsigned to, ImDrawFlags corners) {
        int first = pen.list->VtxBuffer.Size;
        pen.list->AddRectFilled({low.x, top}, {high.x, bottom}, paint(from), corner, corners);
        ImGui::ShadeVertsLinearColorGradientKeepAlpha(pen.list, first, pen.list->VtxBuffer.Size, {0, top}, {0, bottom}, paint(from), paint(to));
    };
    run(low.y, shade, 0x8e8e97, 0xb4b4bb, ImDrawFlags_RoundCornersTop);
    run(shade, sill, 0xb4b4bb, 0xcfcfd5, ImDrawFlags_RoundCornersNone);
    run(sill, high.y, 0xcfcfd5, 0xf4f4f6, ImDrawFlags_RoundCornersBottom);
}

void view::draw(const Pen& pen, const Box& box, const Picture& room) {
    // By night there's only the dark line of the recess, with a lip that catches light along the bottom.
    static const Shadow recess[] = {{1, 0, 1, look::dark.edge}, {0, 0, 1, paint(0x060607)}};
    if (pen.look.light) wall(pen, box.inset(-3));
    else shadow::draw(pen, box, look::wide, recess);

    // The picture covers the view whatever shape it is, running two pixels past it all round, and more is cut from the right, where
    // the room is dark.
    float across = std::max(box.w, box.h * room.wide / room.tall) + 4, tall = across * room.tall / room.wide;
    float left = (across - box.w) * 0.3f / across, top = (tall - box.h) / 2 / tall;
    ImVec2 from{left, top}, to{left + box.w / across, top + box.h / tall};
    pen.list->AddImageRounded(ImTextureID(room.texture.Get()), pen.low(box), pen.high(box), from, to, IM_COL32_WHITE, look::wide * pen.scale);

    // The frame's thin shadow on the top of the view, a row of the screen at a time so it follows the round corners.
    float first = pen.low(box).y, rows = std::round(5 * pen.scale);
    for (float index = 0; index < rows; index++) {
        pen.list->PushClipRect({pen.low(box).x, first + index}, {pen.high(box).x, first + index + 1});
        pen.fill(box, look::wide, paint(0, 0.55f * (1 - (index + 0.5f) / rows)));
        pen.list->PopClipRect();
    }
    static const Shadow rim[] = {{0, 0, 1, look::dark.line, true}};
    shadow::draw(pen, box, look::wide, rim);
}
