// The approved look: the colours in dark and in light, the shadows and the sizes of look.css in
// prototypes/editor, with the glass of palette.css, under the names they have there. It holds what
// something draws so far, and each piece brings the rest it needs.
#pragma once

#include <imgui.h>

#include <span>

namespace orrery::ui {

// A colour from the style sheet, as it's written there, and how much of it shows.
constexpr ImU32 paint(unsigned hex, float alpha = 1) {
    return IM_COL32(hex >> 16 & 255, hex >> 8 & 255, hex & 255, int(alpha * 255 + 0.5f));
}


// One CSS box-shadow, in the page's pixels. It moves down, spreads out from the box and is blurred,
// or falls inside the box.
struct Shadow {
    float down, blur, spread;
    ImU32 colour;
    bool inside = false;
};


// One colour of a gradient that runs from the top of a box to its foot. It lies this share of the
// way down, and then this many of the page's pixels further.
struct Stop {
    ImU32 colour;
    float share = 0, further = 0;
};


// What a sheet of glass does to what's behind it. The blur is the standard deviation in the page's
// pixels, as CSS gives it. rich and glow are how many times as strong and as bright the colours get
// before the tint goes over them.
struct Glass {
    float blur;
    float rich, glow;
    ImU32 tint;
};


// The command box's sheet of glass and what's written on it.
struct Pane {
    Glass glass;
    std::span<const Shadow> shadow, rim;

    // The same three greys for words as Look has.
    ImU32 ink, dim, faint;

    // The line under what's typed, what lies under the chosen row, and the line round a key's name.
    ImU32 line, lit, key;

    // What everything behind the pane sinks under.
    ImU32 dimming;
};


struct Look {
    // The surfaces. A raised one floats over the rest, and the sheet calls it float.
    ImU32 backdrop, panel, raised;

    // The line round a panel, and the one between two of its sections.
    ImU32 edge, line;

    // What a control is sunk into, the same under the pointer, the empty part of a slider or a
    // scrollbar, and the line round a small picture or a patch of colour. The sheet calls the second
    // one fillHover.
    ImU32 fill, lit, track, ring;

    // The raised one of a few choices, and what's switched on or filled in.
    ImU32 thumb, accent;

    // The accent for lines, such as the one round a field that's being typed in, and what lies under
    // selected letters. The page leaves the second to Chrome, and it's Chrome's colour here.
    ImU32 accentBright, chosen;

    // A pill along the top, which rests on the backdrop itself, and the line round a key's name.
    ImU32 pill, rim;

    // Three greys for words, from what's read first to what's read last.
    ImU32 ink, dim, faint;

    // The letters X, Y and Z.
    ImU32 axes[3];

    // The weight of whatever stands out. Pale letters on the dark spread a little and dark ones on
    // card are eaten into, so it's higher in light to look the same.
    int strong;

    // A panel rests on the backdrop, so its shadow is short and close. What floats throws a longer
    // one, and what opens over the rest throws the longest. The thumb is the raised one of a few
    // choices.
    std::span<const Shadow> resting, floating, lifted, thumbShadow, pillShadow;

    // The view is let into the backdrop. In light it's cut through a wall whose thickness shows, in
    // these colours, and in dark there's no wall. The well is the lines round whichever there is.
    std::span<const Stop> wall;
    std::span<const Shadow> well;

    // How much of the view's light a panel's face takes at its edge, how much of it the line there
    // keeps back, and how much falls on the backdrop beside the view. The sheet calls the first two
    // catch and cover.
    float caught, kept, spilt;

    Pane pane;
};


namespace look {

// The shadows, each with the one that lies on top first.
namespace night {

inline constexpr Shadow resting[] = {
    {0, 0, 1, paint(0, 0.35f)},
    {2, 3, 0, paint(0, 0.45f)},
    {6, 14, 0, paint(0, 0.4f)},
};

inline constexpr Shadow lifted[] = {
    {0, 0, 1, paint(0xffffff, 0.1f), true}, {1, 0, 0, paint(0xffffff, 0.1f), true}, {1, 2, 0, paint(0, 0.4f)}, {10, 28, 0, paint(0, 0.4f)},
    {24, 48, -12, paint(0, 0.7f)},
};

inline constexpr Shadow thumb[] = {
    {1, 0, 0, paint(0xffffff, 0.08f), true},
    {1, 2, 0, paint(0, 0.35f)},
};

inline constexpr Shadow pill[] = {{0, 0, 1, paint(0xffffff, 0.08f), true}};

inline constexpr Shadow well[] = {
    {0, 0, 1, paint(0x060607)},
    {1, 0, 1, paint(0x343437)},
};

inline constexpr Shadow pane[] = {
    {2, 6, 0, paint(0, 0.35f)},
    {24, 70, 0, paint(0, 0.55f)},
};

inline constexpr Shadow rim[] = {
    {0, 0, 1, paint(0xffffff, 0.13f), true},
    {1, 0, 0, paint(0xffffff, 0.2f), true},
};

} // namespace night


namespace noon {

inline constexpr Shadow resting[] = {
    {0, 0, 0.5f, paint(0x141428, 0.13f)},
    {1, 1.5f, 0, paint(0x141428, 0.1f)},
    {4, 8, -2, paint(0x141428, 0.1f)},
    {14, 24, -10, paint(0x141428, 0.16f)},
};

inline constexpr Shadow lifted[] = {
    {0, 0, 1, paint(0xffffff, 0.9f), true}, {0, 0, 0.5f, paint(0x141428, 0.18f)}, {1, 3, 0, paint(0x141428, 0.12f)},
    {10, 26, 0, paint(0x141428, 0.16f)},    {28, 56, -12, paint(0x141428, 0.3f)},
};

inline constexpr Shadow thumb[] = {
    {0, 0, 0.5f, paint(0, 0.08f)},
    {1, 2, 0, paint(0, 0.12f)},
    {2, 5, 0, paint(0, 0.07f)},
};

inline constexpr Shadow pill[] = {
    {0, 0, 1, paint(0xffffff, 0.9f), true},
    {0, 0, 0.5f, paint(0x141428, 0.12f)},
    {1, 2, 0, paint(0x141428, 0.1f)},
    {3, 8, 0, paint(0x141428, 0.05f)},
};

// In shade under the top, and catching the daylight along the sill.
inline constexpr Stop wall[] = {
    {paint(0x8e8e97)},
    {paint(0xb4b4bb), 0, 24},
    {paint(0xcfcfd5), 0.6f},
    {paint(0xf4f4f6), 1},
};

inline constexpr Shadow well[] = {
    {1, 0, 0, paint(0xffffff)},
    {0, 0, 0.5f, paint(0x141428, 0.16f)},
};

inline constexpr Shadow pane[] = {
    {0, 0, 0.5f, paint(0, 0.3f)},
    {2, 6, 0, paint(0, 0.14f)},
    {26, 70, 0, paint(0, 0.38f)},
};

inline constexpr Shadow rim[] = {
    {0, 0, 1, paint(0xffffff, 0.75f), true},
    {1, 0, 0, paint(0xffffff), true},
};

} // namespace noon

// The line that keeps the view's edge where the room is as dark as the backdrop. The view has the
// dark's colours in light too.
inline constexpr Shadow viewEdge[] = {{0, 0, 1, paint(0xffffff, 0.07f), true}};

// The knob of a slider and of a switch, which is the same in dark and in light, and the shadow under
// each.
inline constexpr ImU32 knob = paint(0xf4f4f5);
inline constexpr Shadow knobShadow[] = {
    {0, 0, 0.5f, paint(0, 0.3f)},
    {1, 2, 0, paint(0, 0.5f)},
    {3, 6, 0, paint(0, 0.3f)},
};
inline constexpr Shadow switchShadow[] = {{1, 2, 0, paint(0, 0.5f)}};

// The marker of the colour picker, which is a white line and its shadow, and the line inside the edge
// of its square. They lie on colours of their own, so they're the same in dark and in light.
inline constexpr Shadow markerShadow[] = {
    {0, 0, 2, paint(0xffffff)},
    {1, 4, 0, paint(0, 0.6f)},
};
inline constexpr Shadow shadeEdge[] = {{0, 0, 1, paint(0xffffff, 0.1f), true}};

// Selected letters, in dark and in light.
inline constexpr ImU32 onChosen = paint(0xffffff);

// How much of the wall shows round the view.
inline constexpr float thick = 3;

// What floats is what's lifted, but for the longest shadow, which comes last.
constexpr std::span<const Shadow> shorter(std::span<const Shadow> lifted) { return lifted.first(lifted.size() - 1); }


inline constexpr Look dark{
    .backdrop = paint(0x151516),
    .panel = paint(0x212123),
    .raised = paint(0x2b2b2e),
    .edge = paint(0x343437),
    .line = paint(0xffffff, 0.07f),
    .fill = paint(0xffffff, 0.06f),
    .lit = paint(0xffffff, 0.1f),
    .track = paint(0xffffff, 0.1f),
    .ring = paint(0xffffff, 0.14f),
    .thumb = paint(0xffffff, 0.13f),
    .accent = paint(0x2f7ef0),
    .accentBright = paint(0x6db0ff),
    .chosen = paint(0x0b3fa9),
    .pill = paint(0xffffff, 0.06f),
    .rim = paint(0xffffff, 0.08f),
    .ink = paint(0xededef),
    .dim = paint(0xb4b4ba),
    .faint = paint(0x9b9ba2),
    .axes = {paint(0xf56d67), paint(0x7ccb52), paint(0x6796f8)},
    .strong = 600,
    .resting = night::resting,
    .floating = shorter(night::lifted),
    .lifted = night::lifted,
    .thumbShadow = night::thumb,
    .pillShadow = night::pill,
    .wall = {},
    .well = night::well,
    .caught = 0.13f,
    .kept = 0,
    .spilt = 0.2f,
    .pane =
        {
            .glass = {.blur = 44, .rich = 2, .glow = 1.4f, .tint = paint(0x1e1e20, 0.6f)},
            .shadow = night::pane,
            .rim = night::rim,
            .ink = paint(0xffffff, 0.94f),
            .dim = paint(0xffffff, 0.76f),
            .faint = paint(0xffffff, 0.64f),
            .line = paint(0xffffff, 0.09f),
            .lit = paint(0xffffff, 0.12f),
            .key = paint(0xffffff, 0.13f),
            .dimming = paint(0, 0.26f),
        },
};

inline constexpr Look day{
    .backdrop = paint(0xdfdfe2),
    .panel = paint(0xf8f8f9),
    .raised = paint(0xfdfdfe),
    .edge = paint(0xffffff),
    .line = paint(0x141428, 0.09f),
    .fill = paint(0x141428, 0.055f),
    .lit = paint(0x141428, 0.09f),
    .track = paint(0x141428, 0.14f),
    .ring = paint(0, 0.16f),
    .thumb = paint(0xffffff),
    .accent = paint(0x1f6fe5),
    .accentBright = paint(0x0b5cce),
    .chosen = paint(0x3064ce),
    .pill = paint(0xf6f6f8),
    .rim = paint(0x141428, 0.16f),
    .ink = paint(0x1c1c1f),
    .dim = paint(0x47474d),
    .faint = paint(0x5f5f66),
    .axes = {paint(0xc2342c), paint(0x3b7618), paint(0x2a5cd0)},
    .strong = 700,
    .resting = noon::resting,
    .floating = shorter(noon::lifted),
    .lifted = noon::lifted,
    .thumbShadow = noon::thumb,
    .pillShadow = noon::pill,
    .wall = noon::wall,
    .well = noon::well,
    .caught = 0.05f,
    .kept = 0.8f,
    .spilt = 0.1f,
    .pane =
        {
            .glass = {.blur = 44, .rich = 1.5f, .glow = 1.5f, .tint = paint(0xfbfbfd, 0.84f)},
            .shadow = noon::pane,
            .rim = noon::rim,
            .ink = paint(0x161618),
            .dim = paint(0x37373c),
            .faint = paint(0x4c4c52),
            .line = paint(0x141428, 0.12f),
            .lit = paint(0x141428, 0.1f),
            .key = paint(0x141428, 0.2f),
            .dimming = paint(0x181820, 0.16f),
        },
};


// The one family everything is written in.
inline constexpr const char* family = "Segoe UI Variable Text";

// Its three sizes, which the sheet calls small, text and title.
inline constexpr float little = 12, normal = 13, large = 17;

// Corner radii, of panels, of controls and of small things inside controls.
inline constexpr float wide = 14, round = 8, tight = 6;

// The space between panels, and the space at a panel's sides.
inline constexpr float gap = 8, side = 16;

// How far the pointer goes across before a press is a drag.
inline constexpr float slack = 3;

// How long movements last, in milliseconds: something sliding to a new place, and a colour fading.
inline constexpr float slide = 200, fade = 150;

// How far over a panel's face the view's light goes, from the side and from above.
inline constexpr float reach = 150, reachUnder = 100;

} // namespace look

} // namespace orrery::ui
