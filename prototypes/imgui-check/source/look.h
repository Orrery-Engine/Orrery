#pragma once
// The approved look: its colours in dark and in light, its sizes and its shadows, copied from look.css, frame.css and palette.css
// under the names they have there.
#include "glass.h"
#include "shadow.h"
#include <vector>

constexpr ImU32 paint(unsigned hex, float alpha = 1) {
    return IM_COL32(hex >> 16 & 255, hex >> 8 & 255, hex & 255, int(alpha * 255 + 0.5f));
}

// Part of the way from one colour to another.
constexpr ImU32 mix(ImU32 from, ImU32 to, float part) {
    ImU32 mixed = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        float one = float(from >> shift & 255), other = float(to >> shift & 255);
        mixed |= ImU32(one + (other - one) * part + 0.5f) << shift;
    }
    return mixed;
}

// What's selected or active. `fill` is for areas, and `line` is brighter, for lines and text.
struct Accent {
    ImU32 fill, line;
};

// The command box's sheet of glass and what's written on it.
struct Pane {
    Glass glass;
    // The sheet when it isn't glass.
    ImU32 solid;
    ImU32 rim, top, ink, dim, faint, line, lit, key;
    // What the rest of the window sinks under.
    ImU32 dimming;
    std::vector<Shadow> shadow;
};

struct Look {
    bool light;
    ImU32 backdrop, panel, edge, ink, dim, faint, fill, lit, track, thumb, line, rim, ring, otis, you, axes[3];
    // Behind selected text. The page leaves this to the browser, and it's what Chrome draws there.
    ImU32 chosen;
    // How much of the view's light a panel's face takes at its edge, and how much of it the line there keeps back.
    float caught, kept;
    Accent accent;
    // The weight of whatever stands out.
    int strong;
    std::vector<Shadow> resting, floating, thumbShadow;
    // The controls along the top, which rest on the backdrop itself.
    struct {
        ImU32 fill, lit;
        std::vector<Shadow> shadow;
    } pill;
    Pane pane;
};

namespace look {
    struct Accents {
        Accent dark, day;
    };
    constexpr Accents blue{{paint(0x2f7ef0), paint(0x6db0ff)}, {paint(0x1f6fe5), paint(0x0b5cce)}};
    // The one in use.
    constexpr Accents accent = blue;

    inline const Look dark{
        .light = false,
        .backdrop = paint(0x151516), .panel = paint(0x212123), .edge = paint(0x343437),
        .ink = paint(0xededef), .dim = paint(0xb4b4ba), .faint = paint(0x9b9ba2),
        .fill = paint(0xffffff, 0.06f), .lit = paint(0xffffff, 0.1f), .track = paint(0xffffff, 0.1f), .thumb = paint(0xffffff, 0.13f), .line = paint(0xffffff, 0.07f), .rim = paint(0xffffff, 0.08f), .ring = paint(0xffffff, 0.14f),
        .otis = paint(0xf47fb4), .you = paint(0xf4f4f5), .axes = {paint(0xf56d67), paint(0x7ccb52), paint(0x6796f8)},
        .chosen = paint(0x0b3fa9), .caught = 0.13f, .kept = 0,
        .accent = accent.dark,
        .strong = 600,
        .resting = {{0, 0, 1, paint(0, 0.35f)}, {2, 3, 0, paint(0, 0.45f)}, {6, 14, 0, paint(0, 0.4f)}},
        .floating = {{0, 0, 1, paint(0xffffff, 0.1f), true}, {1, 0, 0, paint(0xffffff, 0.1f), true}, {1, 2, 0, paint(0, 0.4f)}, {10, 28, 0, paint(0, 0.4f)}},
        .thumbShadow = {{1, 0, 0, paint(0xffffff, 0.08f), true}, {1, 2, 0, paint(0, 0.35f)}},
        .pill = {paint(0xffffff, 0.06f), paint(0xffffff, 0.1f), {{0, 0, 1, paint(0xffffff, 0.08f), true}}},
        .pane = {
            .glass = {.blur = 44, .rich = 2, .glow = 1.4f, .tint = paint(0x1e1e20, 0.6f)}, .solid = paint(0x2b2b2e),
            .rim = paint(0xffffff, 0.13f), .top = paint(0xffffff, 0.2f),
            .ink = paint(0xffffff, 0.94f), .dim = paint(0xffffff, 0.76f), .faint = paint(0xffffff, 0.64f),
            .line = paint(0xffffff, 0.09f), .lit = paint(0xffffff, 0.12f), .key = paint(0xffffff, 0.13f),
            .dimming = paint(0, 0.26f),
            .shadow = {{2, 6, 0, paint(0, 0.35f)}, {24, 70, 0, paint(0, 0.55f)}},
        },
    };
    inline const Look day{
        .light = true,
        .backdrop = paint(0xdfdfe2), .panel = paint(0xf8f8f9), .edge = paint(0xffffff),
        .ink = paint(0x1c1c1f), .dim = paint(0x47474d), .faint = paint(0x5f5f66),
        .fill = paint(0x141428, 0.055f), .lit = paint(0x141428, 0.09f), .track = paint(0x141428, 0.14f), .thumb = paint(0xffffff), .line = paint(0x141428, 0.09f), .rim = paint(0x141428, 0.16f), .ring = paint(0, 0.16f),
        .otis = paint(0xd43c84), .you = paint(0x1c1c1f), .axes = {paint(0xc2342c), paint(0x3b7618), paint(0x2a5cd0)},
        .chosen = paint(0x3064ce), .caught = 0.05f, .kept = 0.8f,
        .accent = accent.day,
        .strong = 700,
        .resting = {{0, 0, 0.5f, paint(0x141428, 0.13f)}, {1, 1.5f, 0, paint(0x141428, 0.1f)}, {4, 8, -2, paint(0x141428, 0.1f)}, {14, 24, -10, paint(0x141428, 0.16f)}},
        .floating = {{0, 0, 1, paint(0xffffff, 0.9f), true}, {0, 0, 0.5f, paint(0x141428, 0.18f)}, {1, 3, 0, paint(0x141428, 0.12f)}, {10, 26, 0, paint(0x141428, 0.16f)}},
        .thumbShadow = {{0, 0, 0.5f, paint(0, 0.08f)}, {1, 2, 0, paint(0, 0.12f)}, {2, 5, 0, paint(0, 0.07f)}},
        .pill = {paint(0xf6f6f8), paint(0xffffff), {{0, 0, 1, paint(0xffffff, 0.9f), true}, {0, 0, 0.5f, paint(0x141428, 0.12f)}, {1, 2, 0, paint(0x141428, 0.1f)}, {3, 8, 0, paint(0x141428, 0.05f)}}},
        .pane = {
            .glass = {.blur = 44, .rich = 1.5f, .glow = 1.5f, .tint = paint(0xfbfbfd, 0.84f)}, .solid = paint(0xfdfdfe),
            .rim = paint(0xffffff, 0.75f), .top = paint(0xffffff),
            .ink = paint(0x161618), .dim = paint(0x37373c), .faint = paint(0x4c4c52),
            .line = paint(0x141428, 0.12f), .lit = paint(0x141428, 0.1f), .key = paint(0x141428, 0.2f),
            .dimming = paint(0x181820, 0.16f),
            .shadow = {{0, 0, 0.5f, paint(0, 0.3f)}, {2, 6, 0, paint(0, 0.14f)}, {26, 70, 0, paint(0, 0.38f)}},
        },
    };

    constexpr ImU32 knob = paint(0xf4f4f5);
    constexpr Shadow knobShadow[] = {{0, 0, 0.5f, paint(0, 0.3f)}, {1, 2, 0, paint(0, 0.5f)}, {3, 6, 0, paint(0, 0.3f)}};

    // Corner radii: panels, controls, and the small things inside controls.
    constexpr float wide = 14, round = 8, tight = 6;
    // The space between panels, the space at a panel's sides, and the inspector's column of names.
    constexpr float gap = 8, side = 16, names = 76;
}
