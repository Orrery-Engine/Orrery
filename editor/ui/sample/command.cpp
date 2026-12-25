// The command box as palette.css and offers.js have it before anything is typed, with some of what
// it offers.
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/look.h"
#include "ui/sample/parts.h"
#include "ui/sample/shapes.h"
#include "ui/shadow.h"
#include "ui/text.h"

#include <algorithm>
#include <cstddef>
#include <span>

namespace orrery::ui {

// The box's corners, and those of the light on its chosen row.
constexpr float corner = 18;
constexpr float litCorner = 10;

// The height of the line that's typed in, of a row, and of a line of a row's text.
constexpr float asked = 56;
constexpr float row = 40;
constexpr float line = 18;

// The height of a group's name with the space round it, and the space over it for the first group
// and for the others. Then the height of the name itself.
constexpr float under = 20;
constexpr float overFirst = 4;
constexpr float overNext = 12;
constexpr float named = 16;

// The space round the list, and at the sides of a row inside it. The page's scrollbar takes some
// more on the right, and the rows end where they would beside one.
constexpr float inset = 8;
constexpr float side = 12;
constexpr float scrollbar = 10;

// From a row's side to its name, and from a name to what's said about it.
constexpr float name = 36;
constexpr float about = 12;

// An icon's size in a row and in the line that's typed in.
constexpr float small = 16;
constexpr float large = 20;

// The height of the bar over the room, as the page places the box from the window's top.
constexpr float bar = 44;

// The least space between the box and the sides of the room.
constexpr float margin = 24;


struct Offer {
    const char* icon;
    const char* name;
    const char* about = "";
    const char* worth = ""; // what it is now, or the key for it
    bool key = false;       // whether worth is a key
    bool on = false;
};


struct Group {
    const char* name;
    std::span<const Offer> offers;
};


constexpr Offer lamp[] = {
    {"crosshair", "Focus on Lamp", "", "F", true},
    {"eye-slash", "Hide Lamp"},
};

constexpr Offer last[] = {{"play", "Play", "Run the game in the whole window"}};

constexpr Offer editor[] = {
    {"grid-nine", "Grid", "Lines on the floor", "Off"},
    {"magnet", "Snap while dragging", "", "On", false, true},
    {"cursor", "Select tool", "", "Q", true},
    {"arrows-out-cardinal", "Move tool", "", "W", true, true},
    {"arrows-clockwise", "Rotate tool", "", "E", true},
    {"arrows-out-simple", "Scale tool", "", "R", true},
};

constexpr Group groups[] = {{"Lamp", lamp}, {"Last run", last}, {"Editor", editor}};


// Calls head with each group's name and offer with each row, and how far down the list each one
// starts, for as many as fit in this height. Gives back how far down the last of them ends.
template <class Head, class Row>
static float list(float most, Head head, Row offer) {
    float down = 0;

    for (const Group& group : groups) {
        float over = down > 0 ? overNext : overFirst;
        // A name with no row under it says nothing.
        if (down + over + under + row > most) {
            break;
        }
        head(down + over, group);
        down += over + under;

        for (const Offer& each : group.offers) {
            if (down + row > most) {
                return down;
            }
            offer(down, each);
            down += row;
        }
    }

    return down;
}


// Draws a row whose top left corner is here and that ends at right.
static void draw(const Pen& pen, const Offer& offer, float left, float top, float right) {
    const Pane& pane = pen.look.pane;
    float middle = top + (row - line) / 2;

    auto weight = offer.on ? icon::Weight::filled : icon::Weight::regular;
    float centred = top + (row - small) / 2;
    // The page keeps 24 pixels for a small picture and puts an icon in the middle of them.
    icon::draw(pen, offer.icon, left + side + 4, centred, small, pane.dim, weight);

    float at = left + side + name;
    text::draw(pen, body, at, middle, line, pane.ink, offer.name);
    at += text::width(body, offer.name) + about;
    text::draw(pen, body, at, middle, line, pane.faint, offer.about);

    float end = right - side;
    if (offer.key) {
        sample::key(pen, end, middle, pane.key, pane.dim, offer.worth);
    } else {
        float start = end - text::width(fine, offer.worth);
        text::draw(pen, fine, start, middle, line, pane.faint, offer.worth);
    }
}


void sample::command(const Pen& pen, const Box& room, float width, float height) {
    const Pane& pane = pen.look.pane;
    auto nothing = [](float, const auto&) {};

    // The page's own arithmetic, from .answers in palette.css and spread in palette.js.
    float wide = std::clamp(540 + (width - 1366) * 0.253f, 540.0f, 680.0f);
    float top = room.y - bar + std::max(64.0f, height * 0.115f);
    float most = std::min(464.0f, height * 0.43f) - 2 * inset;

    wide = std::min(wide, room.w - 2 * margin);
    float left = std::min((width - wide) / 2 + 4, room.right() - margin - wide);
    float tall = asked + 2 * inset + list(most, nothing, nothing);
    Box box{std::max(left, room.x + margin), top, wide, tall};

    pen.fill(room, look::wide, pane.dimming);
    shadow::draw(pen, box, corner, pane.shadow);
    glass::draw(pen, box, corner, pane.glass);

    float typing = box.y + (asked - large) / 2;
    icon::draw(pen, "magnifying-glass", box.x + 18, typing, large, pane.dim);
    text::draw(pen, typed, box.x + 48, box.y, asked, pane.faint, "Run a command");
    key(pen, box.right() - 16, box.y + (asked - line) / 2 - 0.5f, pane.key, pane.dim, "Esc");
    pen.fill({box.x, box.y + asked, box.w, pen.hair()}, 0, pane.line);

    float start = box.x + inset;
    float end = box.right() - inset - scrollbar;
    float first = box.y + asked + inset;
    bool lit = true;

    auto head = [&](float down, const Group& group) {
        text::draw(pen, fine, start + side, first + down, named, pane.faint, group.name);
    };
    auto offer = [&](float down, const Offer& each) {
        // The first row is the chosen one.
        if (lit) {
            pen.fill({start, first + down, end - start, row}, litCorner, pane.lit);
            lit = false;
        }
        draw(pen, each, start, first + down, end);
    };
    list(most, head, offer);

    shadow::draw(pen, box, corner, pane.rim);
}

} // namespace orrery::ui
