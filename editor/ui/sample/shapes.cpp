// Panels, their headers and the names of keys.
#include "ui/sample/shapes.h"

#include "ui/look.h"
#include "ui/shadow.h"
#include "ui/text.h"

#include <algorithm>

namespace orrery::ui {

// The height of a panel's header, and the space between its title and what follows it.
constexpr float headerTall = 44;
constexpr float after = 8;

// A key's box: its height, which is its least width too, the space at its sides, its corners and
// the height of its line of text.
constexpr float keyTall = 18;
constexpr float keySide = 4;
constexpr float keyRound = 5;


void sample::panel(const Pen& pen, const Box& box) {
    float hair = pen.hair();

    shadow::draw(pen, box, look::wide, pen.look.resting);
    pen.fill(box, look::wide, pen.look.edge);
    pen.fill(box.inset(hair), look::wide - hair, pen.look.panel);
}


void sample::header(
    const Pen& pen,
    const Box& box,
    const std::string& title,
    const std::string& aside
) {
    float left = box.x + look::side;
    text::draw(pen, strong, left, box.y, headerTall, pen.look.ink, title);

    left += text::width(strong, title) + after;
    text::draw(pen, fine, left, box.y, headerTall, pen.look.faint, aside);
}


float sample::key(
    const Pen& pen,
    float right,
    float top,
    ImU32 line,
    ImU32 colour,
    const std::string& name
) {
    float width = text::width(fine, name);
    float wide = std::max(keyTall, width + 2 * keySide);
    Box box{right - wide, top, wide, keyTall};

    const Shadow ring[] = {{0, 0, 1, line, true}};
    shadow::draw(pen, box, keyRound, ring);
    text::draw(pen, fine, box.x + (wide - width) / 2, top, keyTall, colour, name);

    return box.x;
}

} // namespace orrery::ui
