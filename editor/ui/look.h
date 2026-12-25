// The approved look: the colours in dark and in light and the sizes of prototypes/editor/look.css,
// under the names they have there. It holds what something draws so far, and each piece brings the
// rest it needs.
#pragma once

#include <imgui.h>

namespace orrery::ui {

// A colour from the style sheet, as it's written there, and how much of it shows.
constexpr ImU32 paint(unsigned hex, float alpha = 1) {
    return IM_COL32(hex >> 16 & 255, hex >> 8 & 255, hex & 255, int(alpha * 255 + 0.5f));
}


struct Look {
    // The surfaces. A raised one floats over the rest, and the sheet calls it float.
    ImU32 backdrop, panel, raised;

    // The line round a panel, and the one between two of its sections.
    ImU32 edge, line;

    // What a control is sunk into.
    ImU32 fill;

    // Three greys for words, from what's read first to what's read last.
    ImU32 ink, dim, faint;

    // The letters X, Y and Z.
    ImU32 axes[3];

    // The weight of whatever stands out. Pale letters on the dark spread a little and dark ones on
    // card are eaten into, so it's higher in light to look the same.
    int strong;
};


namespace look {

inline constexpr Look dark{
    .backdrop = paint(0x151516),
    .panel = paint(0x212123),
    .raised = paint(0x2b2b2e),
    .edge = paint(0x343437),
    .line = paint(0xffffff, 0.07f),
    .fill = paint(0xffffff, 0.06f),
    .ink = paint(0xededef),
    .dim = paint(0xb4b4ba),
    .faint = paint(0x9b9ba2),
    .axes = {paint(0xf56d67), paint(0x7ccb52), paint(0x6796f8)},
    .strong = 600,
};

inline constexpr Look day{
    .backdrop = paint(0xdfdfe2),
    .panel = paint(0xf8f8f9),
    .raised = paint(0xfdfdfe),
    .edge = paint(0xffffff),
    .line = paint(0x141428, 0.09f),
    .fill = paint(0x141428, 0.055f),
    .ink = paint(0x1c1c1f),
    .dim = paint(0x47474d),
    .faint = paint(0x5f5f66),
    .axes = {paint(0xc2342c), paint(0x3b7618), paint(0x2a5cd0)},
    .strong = 700,
};


// The one family everything is written in.
inline constexpr const char* family = "Segoe UI Variable Text";

// Its three sizes, which the sheet calls small, text and title.
inline constexpr float little = 12, normal = 13, large = 17;

// Corner radii, of panels and of controls.
inline constexpr float wide = 14, round = 8;

// The space between panels, and the space at a panel's sides.
inline constexpr float gap = 8, side = 16;

} // namespace look

} // namespace orrery::ui
