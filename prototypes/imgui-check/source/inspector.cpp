#include "inspector.h"
#include "controls.h"
#include "icon.h"
#include "look.h"
#include "pool.h"
#include <format>

// The most a light gives off, from the prototype's scene.
static constexpr float lumenLimit = 1600;
static constexpr float row = 28, step = 36;

// At most two decimal places, with a real minus sign, which is as wide as a figure and keeps columns straight.
static std::string figure(float value) {
    auto words = std::format("{:.2f}", value);
    words.erase(words.find_last_not_of('0') + 1);
    if (words.back() == '.') words.pop_back();
    if (words[0] == '-') words.replace(0, 1, "\u2212");
    return words;
}

void inspector::draw(const Pen& pen, float x, float y, const Lamp& lamp) {
    float left = x + look::side, end = x + width - look::side;
    // Every control starts where the column of names ends.
    float start = left + look::names + 8, wide = end - start, third = (wide - 8) / 3;
    auto name = [&](const char* words, float top) {
        text::draw(pen, fine, left, top + 5, 18, pen.look.dim, words);
        return left + text::width(fine, words);
    };
    auto section = [&](const char* words, float top) {
        // A see-through line over the panel's own border would show at its ends.
        pen.fill({x + pen.hair(), top, width - 2 * pen.hair(), pen.hair()}, 0, pen.look.line);
        top += pen.hair();
        text::draw(pen, strong, left, top + 13, 18, pen.look.ink, words);
        icon::draw(pen, "caret-down", end - 14, top + 16, 12, pen.look.faint);
        return top + 40;
    };

    controls::panel(pen, {x, y, width, 472 + 2 * pen.hair()});

    Box portrait{left, y + 16, 56, 56};
    const Shadow ring[] = {{0, 0, 1, pen.look.ring, true}};
    // The eye sees strength by its square root.
    pool::draw(pen, portrait, look::round, paint(lamp.colour), std::sqrt(lamp.lumens / lumenLimit));
    shadow::draw(pen, portrait, look::round, ring);
    text::draw(pen, title, portrait.right() + 12, y + 23, 22, pen.look.ink, lamp.name);
    text::draw(pen, fine, portrait.right() + 12, y + 49, 16, pen.look.faint, lamp.id);
    icon::draw(pen, "copy", end - 22, y + 36, 16, pen.look.dim);

    float top = section("Transform", y + 88);
    name("Position", top);
    name("Rotation", top + step);
    for (int axis = 0; axis < 3; axis++) {
        Box place{start + axis * (third + 4), top, third, row}, turn{place.x, top + step, third, row};
        controls::field(pen, place);
        text::draw(pen, fineStrong, place.x + 8, top + 5, 18, pen.look.axes[axis], std::string(1, char('X' + axis)));
        controls::right(pen, place, place.right() - 8, body, pen.look.ink, figure(lamp.position[axis]));
        controls::field(pen, turn);
        controls::dial(pen, turn.x + 8, turn.y + 7, lamp.rotation[axis], pen.look.axes[axis]);
        controls::right(pen, turn, turn.right() - 8, body, pen.look.ink, figure(lamp.rotation[axis]) + "\u00b0");
    }

    top += 2 * step;
    name("Scale", top);
    icon::draw(pen, "link-simple-horizontal", start - 25, top + 7, 14, pen.look.ink);
    Box all{start, top, wide, row};
    controls::field(pen, all);
    float at = all.x + 8;
    for (int axis = 0; axis < 3; axis++) {
        std::string letter(1, char('X' + axis));
        text::draw(pen, fineBold, at, top + 5, 18, pen.look.axes[axis], letter);
        at += text::width(fineBold, letter);
    }
    controls::right(pen, all, all.right() - 8, body, pen.look.ink, figure(lamp.scale));

    top = section("Light", top + step + 4);
    name("Kind", top);
    static constexpr const char* kinds[] = {"Point", "Spot", "Sun"};
    controls::segments(pen, {start, top, wide, row}, kinds, lamp.kind);

    top += step;
    controls::dot(pen, name("Colour", top) + 6, top + 13, 6, pen.look.otis);
    controls::swatch(pen, {start, top, row, row}, paint(lamp.colour));
    Box hex{start + 32, top, wide - 32, row};
    controls::field(pen, hex);
    text::draw(pen, fineStrong, hex.x + 8, top + 5, 18, pen.look.faint, "#");
    text::draw(pen, body, hex.x + 14 + text::width(fineStrong, "#"), top + 5, 18, pen.look.ink, std::format("{:06X}", lamp.colour));

    top += step;
    controls::dot(pen, name("Lumens", top) + 6, top + 13, 6, pen.look.otis);
    controls::slider(pen, {start, top, wide - third - 16, row}, lamp.lumens / lumenLimit);
    Box lumens{end - third, top, third, row};
    controls::field(pen, lumens);
    float unit = controls::right(pen, lumens, lumens.right() - 8, fine, pen.look.faint, "lm");
    controls::right(pen, lumens, unit - 6, body, pen.look.ink, figure(lamp.lumens));
    text::draw(pen, fine, start, top + 34, 16, pen.look.faint, "Otis set this at 14:32:07. It was 300.");

    controls::button(pen, {left, top + 76, end - left, row}, "plus", "Add component");
}
