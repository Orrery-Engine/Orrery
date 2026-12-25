// The frame's own sizes, from prototypes/editor/frame.css, and what gives way when they don't fit.
#include "ui/sample/places.h"

#include "ui/look.h"

#include <algorithm>
#include <vector>

namespace orrery::ui {

// The height of the bar along the top.
constexpr float bar = 44;

// A panel's width, and how tall each of them is. The inspector's is the page's own. The other two
// take up what's left under it in a window 1080 tall.
constexpr float wide = 360;
constexpr float inspectorTall = 474;
constexpr float lettersTall = 310;
constexpr float iconsTall = 228;

// The least the room can be. Any smaller and the glass over it would hide it, and any lower the
// inspector wouldn't fit beside it.
constexpr float leastWide = 640;
constexpr float leastTall = 480;


sample::Places sample::arrange(float width, float height) {
    float inner = width - 2 * look::gap;
    bool beside = inner - look::gap - wide >= leastWide;

    Places places;
    places.room = {look::gap, bar, beside ? inner - look::gap - wide : inner,
                   std::max(height - bar - look::gap, leastTall)};

    float each = std::min(wide, inner);
    places.inspector = {0, 0, each, inspectorTall};
    places.letters = {0, 0, each, lettersTall};
    places.icons = {0, 0, each, iconsTall};

    float down = bar;
    std::vector<Box*> under;

    for (Box* panel : {&places.inspector, &places.letters, &places.icons}) {
        if (!beside || down + panel->h > places.room.bottom()) {
            under.push_back(panel);
            continue;
        }

        panel->x = places.room.right() + look::gap;
        panel->y = down;
        down += panel->h + look::gap;
    }

    // Side by side, and on to another row when the next would go past the window's side.
    float left = look::gap;
    float top = places.room.bottom() + look::gap;
    float tallest = 0;

    for (Box* panel : under) {
        if (left > look::gap && left + panel->w > width - look::gap) {
            left = look::gap;
            top += tallest + look::gap;
            tallest = 0;
        }

        panel->x = left;
        panel->y = top;
        left += panel->w + look::gap;
        tallest = std::max(tallest, panel->h);
    }

    float foot = under.empty() ? places.room.bottom() : top + tallest;
    places.height = foot + look::gap;
    return places;
}

} // namespace orrery::ui
