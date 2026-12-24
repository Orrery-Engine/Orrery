#include "view.h"
#include "look.h"
#include <algorithm>

void view::draw(const Pen& pen, const Box& box, const Picture& room) {
    // The dark line of the recess, with a lip that catches light along the bottom.
    static constexpr Shadow recess[] = {{1, 0, 1, look::edge}, {0, 0, 1, look::well}};
    shadow::draw(pen, box, look::wide, recess);

    // The picture covers the view whatever shape it is, and more is cut from the right, where the room is dark.
    float across = std::max(box.w, box.h * room.wide / room.tall), tall = across * room.tall / room.wide;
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
    static constexpr Shadow rim[] = {{0, 0, 1, look::line, true}};
    shadow::draw(pen, box, look::wide, rim);
}
