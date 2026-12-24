#include "inspector.h"
#include "controls.h"
#include "icon.h"
#include "look.h"
#include "motion.h"
#include "pool.h"
#include <ctime>
#include <format>

static constexpr float row = 28, step = 36;
// Steps and limits from the prototype's scene.js and inspector.js.
static constexpr Range metres{.step = 0.01f}, turns{.step = 1, .mark = "\u00b0"}, factor{.step = 0.01f}, lumens{.step = 5, .least = 0, .most = 1600};
// How long a maker's change takes to count up, in seconds.
static constexpr double crossing = 1.3;

static void credit(Lamp& lamp, bool mine, float was) {
    auto now = std::time(nullptr);
    std::tm local;
    localtime_s(&local, &now);
    lamp.time = std::format("{:02}:{:02}:{:02}", local.tm_hour, local.tm_min, local.tm_sec);
    lamp.mine = mine;
    lamp.was = was;
}

void inspector::arrive(Lamp& lamp, float goal) {
    if (lamp.lumens == goal || lamp.travel) return;
    credit(lamp, false, lamp.lumens);
    if (motion::still()) lamp.lumens = goal;
    else lamp.travel = {lamp.lumens, goal, motion::now()};
}

static void travel(Lamp& lamp, bool taken) {
    float part = std::min(1.0f, float((motion::now() - lamp.travel->start) / crossing));
    if (taken) part = 1;
    lamp.lumens = std::round(lamp.travel->from + (lamp.travel->to - lamp.travel->from) * part * part * (3 - 2 * part));
    if (part == 1) {
        lamp.lumens = lamp.travel->to;
        lamp.travel.reset();
    } else motion::busy();
}

void inspector::draw(const Pen& pen, float x, float y, Lamp& lamp) {
    Box panel{x, y, width, 472 + 2 * pen.hair()};
    // A person who takes hold of a value gets the one the maker sent, at once.
    bool taken = (ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(pen.low(panel), pen.high(panel))) || ImGui::IsKeyPressed(ImGuiKey_Tab);
    if (lamp.travel) travel(lamp, taken);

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

    controls::panel(pen, panel, true);

    Box portrait{left, y + 16, 56, 56};
    const Shadow ring[] = {{0, 0, 1, pen.look.ring, true}};
    // The eye sees strength by its square root.
    pool::draw(pen, portrait, look::round, paint(lamp.colour), std::sqrt(lamp.lumens / lumens.most));
    shadow::draw(pen, portrait, look::round, ring);
    text::draw(pen, title, portrait.right() + 12, y + 23, 22, pen.look.ink, lamp.name);
    text::draw(pen, fine, portrait.right() + 12, y + 49, 16, pen.look.faint, lamp.id);
    icon::draw(pen, "copy", end - 22, y + 36, 16, pen.look.dim);

    float top = section("Transform", y + 88);
    name("Position", top);
    name("Rotation", top + step);
    // A name of its own for each axis of each row.
    static constexpr const char *places[] = {"place x", "place y", "place z"}, *angles[] = {"turn x", "turn y", "turn z"};
    auto across = [&](int axis, float top) { return Box{start + axis * (third + 4), top, third, row}; };
    // All of one row and then all of the next, which is the order Tab takes them in.
    for (int axis = 0; axis < 3; axis++) {
        auto box = across(axis, top);
        std::string letter(1, char('X' + axis));
        controls::number(pen, places[axis], box, box.x + 14 + text::width(fineStrong, letter), box.right() - 8, lamp.position[axis], metres);
        text::draw(pen, fineStrong, box.x + 8, top + 5, 18, pen.look.axes[axis], letter);
    }
    for (int axis = 0; axis < 3; axis++) {
        auto box = across(axis, top + step);
        controls::number(pen, angles[axis], box, box.x + 28, box.right() - 8, lamp.rotation[axis], turns);
        controls::dial(pen, box.x + 8, box.y + 7, lamp.rotation[axis], pen.look.axes[axis]);
    }

    top += 2 * step;
    name("Scale", top);
    icon::draw(pen, "link-simple-horizontal", start - 25, top + 7, 14, pen.look.ink);
    Box all{start, top, wide, row};
    controls::number(pen, "scale", all, all.x + 14 + text::width(fineBold, "XYZ"), all.right() - 8, lamp.scale, factor);
    float at = all.x + 8;
    for (int axis = 0; axis < 3; axis++) {
        std::string letter(1, char('X' + axis));
        text::draw(pen, fineBold, at, top + 5, 18, pen.look.axes[axis], letter);
        at += text::width(fineBold, letter);
    }

    top = section("Light", top + step + 4);
    name("Kind", top);
    static constexpr const char* kinds[] = {"Point", "Spot", "Sun"};
    controls::segments(pen, "kind", {start, top, wide, row}, kinds, lamp.kind);

    top += step;
    controls::dot(pen, name("Colour", top) + 6, top + 13, 6, pen.look.otis);
    controls::swatch(pen, {start, top, row, row}, paint(lamp.colour));
    Box hex{start + 32, top, wide - 32, row};
    controls::field(pen, hex);
    text::draw(pen, fineStrong, hex.x + 8, top + 5, 18, pen.look.faint, "#");
    text::draw(pen, body, hex.x + 14 + text::width(fineStrong, "#"), top + 5, 18, pen.look.ink, std::format("{:06X}", lamp.colour));

    top += step;
    controls::dot(pen, name("Lumens", top) + 6, top + 13, 6, lamp.mine ? pen.look.you : pen.look.otis);
    auto slid = controls::slider(pen, "lumens slider", {start, top, wide - third - 16, row}, lamp.lumens, lumens, lamp.travel.has_value());
    Box box{end - third, top, third, row};
    float unit = box.right() - 8 - text::width(fine, "lm");
    auto typed = controls::number(pen, "lumens", box, box.x + 8, unit - 6, lamp.lumens, lumens);
    text::draw(pen, fine, unit, top + 5, 18, pen.look.faint, "lm");
    if (slid || typed) credit(lamp, true, slid ? *slid : *typed);
    text::draw(pen, fine, start, top + 34, 16, pen.look.faint, std::format("{} set this at {}. It was {:g}.", lamp.mine ? "You" : "Otis", lamp.time, lamp.was));

    controls::button(pen, {left, top + 76, end - left, row}, "plus", "Add component");
}
