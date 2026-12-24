#pragma once
// The approved look's dark colours, sizes and shadows, copied from look.css and frame.css under the names they have there.
#include "shadow.h"

constexpr ImU32 paint(unsigned hex, float alpha = 1) {
    return IM_COL32(hex >> 16 & 255, hex >> 8 & 255, hex & 255, int(alpha * 255 + 0.5f));
}

namespace look {
    constexpr ImU32 backdrop = paint(0x151516), panel = paint(0x212123), edge = paint(0x343437), well = paint(0x060607);
    constexpr ImU32 ink = paint(0xededef), dim = paint(0xb4b4ba), faint = paint(0x9b9ba2), accent = paint(0x2f7ef0);
    constexpr ImU32 fill = paint(0xffffff, 0.06f), track = paint(0xffffff, 0.1f), thumb = paint(0xffffff, 0.13f), line = paint(0xffffff, 0.07f);
    constexpr ImU32 ring = paint(0xffffff, 0.14f), knob = paint(0xf4f4f5), otis = paint(0xf47fb4);
    constexpr ImU32 axes[] = {paint(0xf56d67), paint(0x7ccb52), paint(0x6796f8)};

    // Corner radii: panels, controls, and the small things inside controls.
    constexpr float wide = 14, round = 8, tight = 6;
    // The space between panels, the space at a panel's sides, and the inspector's column of names.
    constexpr float gap = 8, side = 16, names = 76;

    constexpr Shadow resting[] = {{0, 0, 1, paint(0, 0.35f)}, {2, 3, 0, paint(0, 0.45f)}, {6, 14, 0, paint(0, 0.4f)}};
    constexpr Shadow thumbShadow[] = {{1, 0, 0, paint(0xffffff, 0.08f), true}, {1, 2, 0, paint(0, 0.35f)}};
    constexpr Shadow knobShadow[] = {{0, 0, 0.5f, paint(0, 0.3f)}, {1, 2, 0, paint(0, 0.5f)}, {3, 6, 0, paint(0, 0.3f)}};
}
