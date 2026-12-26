// The whole of the icon set in rows, at the size most of them are used.
#include "ui/icon.h"
#include "ui/look.h"
#include "ui/phosphor.h"
#include "ui/sample/parts.h"
#include "ui/sample/shapes.h"

#include <span>
#include <string>

namespace orrery::ui {

// From the panel's top to its first row of icons, the step from one row to the next, and the space
// between the outlines and the solid ones.
constexpr float start = 52;
constexpr float row = 32;
constexpr float between = 8;

// An icon's size, and how many stand in a row.
constexpr float size = 16;
constexpr int across = 8;


void sample::icons(const Pen& pen, const Box& box, const Box& view) {
    auto count = [](auto icons) { return std::to_string(icons.size()); };
    auto counted = count(phosphor::regular) + ", and " + count(phosphor::filled) + " filled";

    panel(pen, box, view);
    header(pen, box, "Icons", counted);

    float left = box.x + look::side;
    float step = (box.w - 2 * look::side - size) / (across - 1);
    float top = box.y + start;

    // Gives back where the next lot starts.
    auto rows = [&](std::span<const phosphor::Icon> icons, icon::Weight weight, ImU32 colour) {
        int column = 0;
        int line = 0;

        for (const auto& each : icons) {
            if (column == across) {
                column = 0;
                line++;
            }

            float x = left + float(column) * step;
            icon::draw(pen, each.name, x, top + float(line) * row, size, colour, weight);
            column++;
        }

        return top + float(line + 1) * row;
    };

    top = rows(phosphor::regular, icon::Weight::regular, pen.look.dim) + between;
    rows(phosphor::filled, icon::Weight::filled, pen.look.ink);
}

} // namespace orrery::ui
