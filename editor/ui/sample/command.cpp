// The command box as palette.css and offers.js have it, with some of what it offers. Nothing it
// offers is done yet: the name of what's chosen goes back to the sheet.
#include "ui/glass.h"
#include "ui/icon.h"
#include "ui/look.h"
#include "ui/popup.h"
#include "ui/sample/offers.h"
#include "ui/sample/parts.h"
#include "ui/sample/shapes.h"
#include "ui/shadow.h"
#include "ui/text.h"
#include "ui/typing.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace orrery::ui {

// The box's corners, and those of the light on its chosen row.
constexpr float corner = 18;
constexpr float litCorner = 10;

// The height of the line that's typed in, of a row, and of a line of a row's text.
constexpr float head = 56;
constexpr float row = 40;
constexpr float line = 18;

// The height of a group's name with the space round it, and the space over it for the first group
// and for the others. Then the height of the name itself.
constexpr float under = 20;
constexpr float overFirst = 4;
constexpr float overNext = 12;
constexpr float nameTall = 16;

// The space round the list, and at the sides of a row inside it.
constexpr float inset = 8;
constexpr float side = 12;

// From a row's side to its name, and from a name to what's said about it.
constexpr float name = 36;
constexpr float about = 12;

// An icon's size in a row and in the line that's typed in.
constexpr float small = 16;
constexpr float large = 20;

// The height of a line of what's typed, how far in from the box's side it starts, and the space
// between it and the key at its end.
constexpr float written = 24;
constexpr float started = 48;
constexpr float apart = 12;

// The height of the bar over the room, as the page places the box from the window's top.
constexpr float bar = 44;

// The least space between the box and the sides of the room.
constexpr float margin = 24;

// The tallest the list is with the space round it, in the page's pixels and as a share of the
// window.
constexpr float tallest = 464;
constexpr float share = 0.43f;

// The space between a row's worth or its key and the key that says Enter takes it.
constexpr float besideKey = 8;
constexpr float besideWorth = 12;


// The spaces that the groups' names go in.
static std::vector<lists::Heading> spaces(const sample::Answers& shown) {
    std::vector<lists::Heading> made;
    for (const auto& group : shown.groups) {
        made.push_back({group.row, (group.row > 0 ? overNext : overFirst) + under});
    }

    return made;
}


// The list of what fits, with these spaces in it, which have to outlive what this gives back.
static lists::Rows shape(const sample::Answers& shown, std::span<const lists::Heading> between, const Pane& pane) {
    return {
        .count = int(shown.found.size()),
        .tall = row,
        .headings = between,
        .corner = litCorner,
        .light = pane.lit,
        .bar = pane.key,
    };
}


// Writes some words with the letters that matched standing out from the rest, and gives back where
// they end. With none that matched they're all in the brighter ink.
static float mark(const Pen& pen, float x, float top, const std::string& words, const std::vector<int>& places, ImU32 ink, ImU32 rest) {
    if (places.empty()) {
        text::draw(pen, body, x, top, line, ink, words);
        return x + text::width(body, words);
    }

    auto matched = [&](size_t byte) { return std::ranges::binary_search(places, int(byte)); };
    size_t from = 0;

    while (from < words.size()) {
        bool stands = matched(from);
        size_t to = from + 1;
        while (to < words.size() && matched(to) == stands) {
            to++;
        }

        std::string piece = words.substr(from, to - from);
        Style style = stands ? strong : body;
        text::draw(pen, style, x, top, line, stands ? ink : rest, piece);
        x += text::width(style, piece);
        from = to;
    }

    return x;
}


// Draws a row. Only the lit one says that Enter takes it.
static void draw(const Pen& pen, const sample::Found& found, const Box& box, bool lit) {
    const Pane& pane = pen.look.pane;
    const sample::Offer& offer = *found.offer;
    float middle = box.y + (row - line) / 2;

    auto weight = offer.on ? icon::Weight::filled : icon::Weight::regular;
    float centred = box.y + (row - small) / 2;
    // The page keeps 24 pixels for a small picture and puts an icon in the middle of them.
    icon::draw(pen, offer.icon, box.x + side + 4, centred, small, pane.dim, weight);

    float at = mark(pen, box.x + side + name, middle, offer.name, found.places, pane.ink, lit ? pane.ink : pane.dim);
    ImU32 quiet = found.aboutPlaces.empty() ? pane.faint : pane.ink;
    mark(pen, at + about, middle, offer.about, found.aboutPlaces, quiet, pane.faint);

    float end = box.right() - side;
    if (lit) {
        end = sample::key(pen, end, middle, pane.key, pane.dim, "Enter") - (offer.key ? besideKey : besideWorth);
    }
    if (offer.key) {
        sample::key(pen, end, middle, pane.key, pane.dim, offer.worth);
    } else {
        float start = end - text::width(fine, offer.worth);
        text::draw(pen, fine, start, middle, line, pane.faint, offer.worth);
    }
}


// The line that's typed in, across the top of the box as far as this. Gives back its words.
static std::string ask(const Pen& pen, const Box& box, float end, const std::string& words) {
    const Pane& pane = pen.look.pane;
    constexpr const char* field = "command";

    float start = box.x + started;
    float wide = end - start;
    typing::Slot slot{
        .box = {start, box.y, wide, head},
        .room = {start, box.y + (head - written) / 2, wide, written},
        .style = typed,
        .colour = pane.ink,
    };

    if (words.empty()) {
        text::draw(pen, typed, start, slot.room.y, written, pane.faint, "Run a command");
    }
    std::string now = typing::line(pen, field, slot, words).words;
    popup::keep(field);

    return now;
}


std::optional<std::string> sample::command(const Pen& pen, const Box& room, float width, float height, Search& search) {
    search::refresh(search, commands);
    if (!search.open) {
        return std::nullopt;
    }

    const Pane& pane = pen.look.pane;

    // The page's own arithmetic, from .answers in palette.css and spread in palette.js.
    float wide = std::clamp(540 + (width - 1366) * 0.253f, 540.0f, 680.0f);
    float top = room.y - bar + std::max(64.0f, height * 0.115f);
    float most = std::min(tallest, height * share) - 2 * inset;

    wide = std::min(wide, room.w - 2 * margin);
    float left = std::min((width - wide) / 2 + 4, room.right() - margin - wide);

    // The height goes by what was typed up to the last frame, as the line that hears this frame's
    // keys is on the glass. With nothing found there's one row's height for the sentence that says
    // so.
    Answers shown = answers(search.words);
    auto between = spaces(shown);
    float needed = shown.found.empty() ? row : float(lists::whole(shape(shown, between, pane)));
    float listTall = std::min(most, needed);
    Box box{std::max(left, room.x + margin), top, wide, head + 2 * inset + listTall};
    popup::hear(pen, box);

    pen.fill({0, 0, width, height}, 0, pane.dimming);
    shadow::draw(pen, box, corner, pane.shadow);
    glass::draw(pen, box, corner, pane.glass);

    float centred = box.y + (head - large) / 2;
    icon::draw(pen, "magnifying-glass", box.x + 18, centred, large, pane.dim);
    float end = key(pen, box.right() - 16, box.y + (head - line) / 2 - 0.5f, pane.key, pane.dim, "Esc");
    search::take(search, ask(pen, box, end - apart, search.words));
    pen.fill({box.x, box.y + head, box.w, pen.hair()}, 0, pane.line);

    shown = answers(search.words);
    between = spaces(shown);
    Box area{box.x + inset, box.y + head + inset, box.w - 2 * inset, listTall};
    if (shown.found.empty()) {
        std::string none = "Nothing here fits \u201c" + search.words + "\u201d.";
        std::string fits = text::fit(body, none, area.w - 2 * side);
        text::draw(pen, body, area.x + side, area.y + (row - line) / 2, line, pane.dim, fits);
    }

    auto draws = [&](const lists::Row& each) {
        for (const Group& group : shown.groups) {
            if (group.row == each.number) {
                text::draw(pen, fine, area.x + side, each.box.y - under, nameTall, pane.faint, group.name);
            }
        }
        draw(pen, shown.found[size_t(each.number)], each.box, each.lit);
    };
    auto chosen = lists::draw(pen, commands, area, shape(shown, between, pane), search.rows, true, draws);
    shadow::draw(pen, box, corner, pane.rim);

    if (!chosen) {
        return std::nullopt;
    }
    popup::shut();
    return shown.found[size_t(*chosen)].offer->name;
}

} // namespace orrery::ui
