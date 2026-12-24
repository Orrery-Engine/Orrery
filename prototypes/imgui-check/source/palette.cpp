#include "palette.h"
#include "controls.h"
#include "icon.h"
#include "look.h"
#include "pool.h"

// The height of the line that's typed in and of a row, and the corners of the box and of the light on a row.
static constexpr float line = 56, row = 40, corner = 18, litCorner = 10;
// The space at the box's sides, and what the page's scrollbar takes.
static constexpr float inset = 8, bar = 10;

// The line round a small picture.
static void frame(const Pen& pen, const Box& box) {
    const Shadow ring[] = {{0, 0, 1, pen.look.ring, true}};
    shadow::draw(pen, box, look::tight, ring);
}

static void light(const Pen& pen, const Box& box, unsigned colour, float lumens) {
    // The eye sees strength by its square root, and 1600 lumens is the most a light gives off.
    pool::draw(pen, box, look::tight, paint(colour), std::sqrt(lumens / 1600));
    frame(pen, box);
}

// A square of the room's picture, `size` of its pixels wide.
static void piece(const Pen& pen, const Box& box, const Picture& room, float left, float top, float size) {
    ImVec2 from{left / room.wide, top / room.tall}, to{(left + size) / room.wide, (top + size) / room.tall};
    pen.list->AddImageRounded(ImTextureID(room.texture.Get()), pen.low(box), pen.high(box), from, to, IM_COL32_WHITE, look::tight * pen.scale);
    frame(pen, box);
}

struct Offer {
    // The name in three parts, with the letters that match what was typed in the middle.
    const char *before, *match, *after, *about, *kind;
    void (*face)(const Pen& pen, const Box& box, const Picture& room);
};
// What the page finds for "la", in its order. The page draws a small studio picture for each asset. Here its lights are the same
// pool the inspector uses, and the prefab and the two materials are pieces of the room.
static const Offer offers[] = {
    {"", "La", "mp", "", "Object", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffb866, 450); }},
    {"", "La", "id table", "", "Prefab", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 690, 600, 148); }},
    {"Hall ", "la", "ntern", "", "Light", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffd69e, 620); }},
    {"door-", "la", "tch", "", "Sound", [](auto& pen, auto& box, auto&) {
        // The page lights the face from one side, from 2c2c2f to 101011 by night, and this is its middle.
        pen.fill(box, look::tight, paint(pen.look.light ? 0xf2f2f4 : 0x1c1c1f));
        ImU32 trace = pen.look.light ? paint(0x141422, 0.36f) : paint(0xffffff, 0.4f);
        // How loud the sound is as it goes, a pixel at a time, as half the height of its trace.
        static constexpr float loud[] = {0, 0, 3, 2, 1, 0, 0, 0, 0, 5.5f, 4.5f, 2.5f, 0.5f, 2, 1.5f, 1, 1, 0, 0, 0, 0, 0};
        pen.fill({box.x + 1, box.y + 12, 22, pen.hair()}, 0, pen.look.ring);
        for (int index = 0; index < 22; index++) pen.fill({box.x + 1 + index, box.y + 12.5f - loud[index], 1, 2 * loud[index]}, 0, trace);
        frame(pen, box);
    }},
    {"P", "la", "y", "Run the game in the whole window", "Editor", [](auto& pen, auto& box, auto&) { icon::draw(pen, "play", box.x + 4, box.y + 4, 16, pen.look.pane.dim); }},
    {"Broken p", "la", "ster", "", "Object", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 486, 545, 124); }},
    {"P", "la", "yer", "", "Object", [](auto& pen, auto& box, auto&) {
        pen.fill(box, look::tight, pen.look.fill);
        icon::draw(pen, "folder-simple", box.x + 5, box.y + 5, 14, pen.look.dim);
        frame(pen, box);
    }},
    {"Floor p", "la", "nks", "", "Material", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 400, 800, 96); }},
    {"Old p", "la", "ster", "", "Material", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 300, 560, 96); }},
    {"Candle f", "la", "me", "", "Light", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffb866, 450); }},
    {"Muzzle f", "la", "sh", "", "Light", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffe6bd, 1600); }},
    // Only the top of this one shows, as on the page.
    {"First p", "la", "yer", "", "Prefab", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 920, 456, 176); }},
};

void palette::draw(const Pen& pen, float wide, float tall, const Picture& room, bool glass) {
    const auto& pane = pen.look.pane;
    pen.fill({0, 0, wide, tall}, 0, pane.dimming);

    float width = std::clamp(540 + (wide - 1366) * 0.253f, 540.0f, 680.0f), height = line + std::min(464.0f, tall * 0.43f);
    // The page centres it on the pill in its top bar, which stands four pixels right of the middle.
    Box box{wide / 2 + 4 - width / 2, std::max(64.0f, tall * 0.115f), width, height};
    shadow::draw(pen, box, corner, pane.shadow);
    if (glass) glass::draw(pen, box, corner, pane.glass);
    else pen.fill(box, corner, pane.solid);

    // The page enlarges its icon to 19.4 while the box opens, and an icon here is a whole number of pixels.
    icon::draw(pen, "magnifying-glass", box.x + 18, box.y + 18, 20, pane.dim);
    text::draw(pen, typed, box.x + 48, box.y + 16, 24, pane.ink, "la");
    controls::key(pen, box.right() - 16, box.y + 19, pane.key, pane.dim, fine, "Esc");

    pen.fill({box.x, box.y + line, box.w, pen.hair()}, 0, pane.line);
    // The last row runs on under the foot of the box.
    pen.list->PushClipRect(pen.low(box), pen.high(box), true);
    float left = box.x + inset + 12, end = box.right() - bar - inset, y = box.y + line + pen.hair() + inset;
    pen.fill({box.x + inset, y, end - box.x - inset, row}, litCorner, pane.lit);
    for (const auto& offer : offers) {
        bool lit = &offer == offers;
        float at = left + 36;
        auto word = [&](Style style, ImU32 colour, const char* words) {
            text::draw(pen, style, at, y + 11, 18, colour, words);
            at += text::width(style, words);
        };
        offer.face(pen, {left, y + 8, 24, 24}, room);
        word(body, lit ? pane.ink : pane.dim, offer.before);
        word(strong, pane.ink, offer.match);
        word(body, lit ? pane.ink : pane.dim, offer.after);
        at += 12;
        word(body, pane.faint, offer.about);
        // Only the lit row says that Enter takes it.
        float right = lit ? controls::key(pen, end - 12, y + 11, pane.key, pane.dim, symbol, "\u21b5") - 12 : end - 12;
        text::draw(pen, fine, right - text::width(fine, offer.kind), y + 11, 18, pane.faint, offer.kind);
        y += row;
    }
    pen.list->PopClipRect();
    // The page has a thirteenth row further down, and its scrollbar keeps twelve pixels at each end for its arrows.
    float shown = box.h - line - pen.hair(), whole = 13 * row + 2 * inset;
    pen.fill({box.right() - 8, box.y + line + pen.hair() + 12, 6, (shown - 24) * shown / whole}, 3, pane.lit);

    const Shadow rim[] = {{1, 0, 0, pane.top, true}, {0, 0, 1, pane.rim, true}};
    shadow::draw(pen, box, corner, rim);
}
