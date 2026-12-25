// The frame's own sizes, from prototypes/editor/frame.css, and what gives way when they don't fit.
#include "ui/sample/places.h"

#include "ui/look.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace orrery::ui {

// The height of the bar along the top.
constexpr float bar = 44;

// The inspector's width, and that of the column on the left, where the page has its scene list.
constexpr float wide = 360;
constexpr float list = 256;

// How tall each panel is. The inspector's is the page's own, and the other two fit their rows.
constexpr float inspectorTall = 474;
constexpr float lettersTall = 310;
constexpr float iconsTall = 324;

// The least the room can be. Any smaller and the glass over it would hide it, and any lower the
// inspector wouldn't fit beside it.
constexpr float leastWide = 640;
constexpr float leastTall = 480;


sample::Places sample::arrange(float width, float height) {
    float inner = width - 2 * look::gap;
    float tall = std::max(height - bar - look::gap, leastTall);
    bool beside = inner - look::gap - wide >= leastWide;
    bool listed = inner - 2 * look::gap - wide - list >= leastWide && tall >= lettersTall + look::gap + iconsTall;

    float left = listed ? look::gap + list + look::gap : look::gap;
    float right = beside ? width - look::gap - wide - look::gap : width - look::gap;

    Places places;
    places.room = {left, bar, right - left, tall};

    float each = std::min(wide, inner);
    places.inspector = {0, 0, each, inspectorTall};
    places.letters = {0, 0, each, lettersTall};
    places.icons = {0, 0, each, iconsTall};

    float down = bar;
    std::vector<Box*> under;
    std::vector<Box*> rest{&places.inspector, &places.letters, &places.icons};

    if (listed) {
        places.letters = {look::gap, bar, list, lettersTall};
        // Down to the room's foot, as the page's scene list goes.
        float top = places.letters.bottom() + look::gap;
        places.icons = {look::gap, top, list, places.room.bottom() - top};
        rest = {&places.inspector};
    }

    for (Box* panel : rest) {
        if (!beside || down + panel->h > places.room.bottom()) {
            under.push_back(panel);
            continue;
        }

        panel->x = places.room.right() + look::gap;
        panel->y = down;
        down += panel->h + look::gap;
    }

    // The rest stand in as many columns as there's room for, each in the shortest so far.
    auto columns = size_t(std::max(1.0f, (inner + look::gap) / (each + look::gap)));
    std::vector<float> feet(columns, places.room.bottom());

    for (Box* panel : under) {
        auto shortest = std::ranges::min_element(feet);
        panel->x = look::gap + float(shortest - feet.begin()) * (each + look::gap);
        panel->y = *shortest + look::gap;
        *shortest = panel->bottom();
    }

    float foot = std::ranges::max(feet);
    places.height = foot + look::gap;
    return places;
}

} // namespace orrery::ui
