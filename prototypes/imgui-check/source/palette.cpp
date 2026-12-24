#include "palette.h"
#include "controls.h"
#include "icon.h"
#include "look.h"
#include "motion.h"
#include "pool.h"
#include "typing.h"
#include <imgui_internal.h>

// The height of the line that's typed in and of a row, and the corners of the box and of the light on a row.
static constexpr float line = 56, row = 40, corner = 18, litCorner = 10;
// The space at the box's sides, and what the page's scrollbar takes.
static constexpr float inset = 8, bar = 10;
// The size of the pill's words beside the box's, and how much the icon grows on the way.
static constexpr float smaller = 13 / 17.0f, iconGrown = 0.3f + 0.7f / 0.765f;
// How much of the next row stays in sight past the lit one, so the list doesn't look as if it ended there, and how far a wheel's notch goes.
static constexpr float peek = 28, notch = 100;

static struct {
    bool wanted = false;
    // 0 in the pill and 1 open.
    motion::Spring open{0, 0, 20};
    // The height it's going to when open, which follows what's in it.
    motion::Spring tall{0, 0, 20};
    std::string words;
    // True while words it was started with are waiting for the caret.
    bool given = false;
    // The lit row, and how far the list has been scrolled.
    int at = 0;
    float scroll = 0;
    // What was being typed in before, which gets the caret back.
    typing::Place from;
} state;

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
    const char *name, *about, *kind;
    void (*face)(const Pen& pen, const Box& box, const Picture& room);
};
// What the page finds for "la", in its order. The page draws a small studio picture for each asset. Here its lights are the same
// pool the inspector uses, and the prefab and the two materials are pieces of the room.
static const Offer offers[] = {
    {"Lamp", "", "Object", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffb866, 450); }},
    {"Laid table", "", "Prefab", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 690, 600, 148); }},
    {"Hall lantern", "", "Light", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffd69e, 620); }},
    {"door-latch", "", "Sound", [](auto& pen, auto& box, auto&) {
        // The page lights the face from one side, from 2c2c2f to 101011 by night, and this is its middle.
        pen.fill(box, look::tight, paint(pen.look.light ? 0xf2f2f4 : 0x1c1c1f));
        ImU32 trace = pen.look.light ? paint(0x141422, 0.36f) : paint(0xffffff, 0.4f);
        // How loud the sound is as it goes, a pixel at a time, as half the height of its trace.
        static constexpr float loud[] = {0, 0, 3, 2, 1, 0, 0, 0, 0, 5.5f, 4.5f, 2.5f, 0.5f, 2, 1.5f, 1, 1, 0, 0, 0, 0, 0};
        pen.fill({box.x + 1, box.y + 12, 22, pen.hair()}, 0, pen.look.ring);
        for (int index = 0; index < 22; index++) pen.fill({box.x + 1 + index, box.y + 12.5f - loud[index], 1, 2 * loud[index]}, 0, trace);
        frame(pen, box);
    }},
    {"Play", "Run the game in the whole window", "Editor", [](auto& pen, auto& box, auto&) { icon::draw(pen, "play", box.x + 4, box.y + 4, 16, pen.look.pane.dim); }},
    {"Broken plaster", "", "Object", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 486, 545, 124); }},
    {"Player", "", "Object", [](auto& pen, auto& box, auto&) {
        pen.fill(box, look::tight, pen.look.fill);
        icon::draw(pen, "folder-simple", box.x + 5, box.y + 5, 14, pen.look.dim);
        frame(pen, box);
    }},
    {"Floor planks", "", "Material", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 400, 800, 96); }},
    {"Old plaster", "", "Material", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 300, 560, 96); }},
    {"Candle flame", "", "Light", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffb866, 450); }},
    {"Muzzle flash", "", "Light", [](auto& pen, auto& box, auto&) { light(pen, box, 0xffe6bd, 1600); }},
    {"First player", "", "Prefab", [](auto& pen, auto& box, auto& room) { piece(pen, box, room, 920, 456, 176); }},
    {"Follow Windows for light and dark", "Light when it is", "Editor", [](auto&, auto&, auto&) {}},
};

bool palette::open() { return state.wanted; }

static void shut() {
    state.wanted = false;
    ImGui::ClearActiveID();
    if (state.from.id) typing::back(state.from);
}

void palette::toggle() {
    if (state.wanted) return shut();
    state.from = typing::place();
    // Whatever was being typed is finished and kept.
    ImGui::ClearActiveID();
    state.wanted = true;
    state.words.clear();
    state.at = 0;
    state.scroll = 0;
}

void palette::begin(const std::string& words) {
    toggle();
    state.words = words;
    state.given = true;
    state.open.at = 1;
}

// It stands in the middle of the bar, which is four pixels right of the window's.
static Box place(float wide) { return {wide / 2 + 4 - 200, 8, 400, 28}; }

void palette::pill(const Pen& pen, float wide) {
    auto at = place(wide);
    if (controls::press(pen, "pill", at)) toggle();
    float lit = motion::ease(ImGui::GetID("pill lit"), ImGui::IsItemHovered(), 150);
    int first = pen.mark();
    pen.fill(at, at.h / 2, mix(pen.look.pill.fill, pen.look.pill.lit, lit));
    shadow::draw(pen, at, at.h / 2, pen.look.pill.shadow);
    icon::draw(pen, "magnifying-glass", at.x + 12, at.y + 6, 16, pen.look.dim);
    text::draw(pen, body, at.x + 36, at.y + 5, 18, pen.look.faint, "Run a command");
    float end = controls::key(pen, at.right() - 6, at.y + 5, pen.look.rim, pen.look.faint, fine, "K");
    controls::key(pen, end - 4, at.y + 5, pen.look.rim, pen.look.faint, fine, "Ctrl");
    // The box takes over from it at once, while the two still lie on each other.
    if (state.open.at > 0) pen.fade(first, 1 - std::min(1.0f, state.open.at * 20));
}

// Where the typed letters are in a name, or nothing when they aren't there.
static const char* match(const char* name, const std::string& words) {
    auto same = [](char one, char other) { return std::tolower(static_cast<unsigned char>(one)) == std::tolower(static_cast<unsigned char>(other)); };
    std::string_view whole = name;
    auto found = std::search(whole.begin(), whole.end(), words.begin(), words.end(), same);
    return found == whole.end() && !words.empty() ? nullptr : name + (found - whole.begin());
}

static void list(const Pen& pen, const Box& answers, const std::vector<const Offer*>& found, bool typed, const Picture& room) {
    const auto& pane = pen.look.pane;
    pen.fill({answers.x, answers.y, answers.w, pen.hair()}, 0, pane.line);
    float left = answers.x + inset + 12, end = answers.right() - bar - inset, top = answers.y + pen.hair() + inset;
    if (found.empty()) return text::draw(pen, body, left, top + 11, 18, pane.dim, "Nothing here fits \u201c" + state.words + "\u201d.");

    float scroll = motion::ease(ImGui::GetID("scroll"), state.scroll, typed ? 0.0f : 150.0f);
    top -= scroll;
    float lit = motion::ease(ImGui::GetID("row"), state.at * row, typed ? 0.0f : 170.0f, motion::quick);
    pen.fill({answers.x + inset, top + lit, end - answers.x - inset, row}, litCorner, pane.lit);
    for (int index = 0; index < int(found.size()); index++) {
        const auto& offer = *found[index];
        bool chosen = index == state.at;
        float at = left + 36, y = top + index * row;
        auto word = [&](Style style, ImU32 colour, const std::string& words) {
            text::draw(pen, style, at, y + 11, 18, colour, words);
            at += text::width(style, words);
        };
        offer.face(pen, {left, y + 8, 24, 24}, room);
        const char* begin = match(offer.name, state.words);
        word(body, chosen ? pane.ink : pane.dim, {offer.name, begin});
        word(strong, pane.ink, {begin, state.words.size()});
        word(body, chosen ? pane.ink : pane.dim, begin + state.words.size());
        at += 12;
        word(body, pane.faint, offer.about);
        // Only the lit row says that Enter takes it.
        float right = chosen ? controls::key(pen, end - 12, y + 11, pane.key, pane.dim, symbol, "\u21b5") - 12 : end - 12;
        text::draw(pen, fine, right - text::width(fine, offer.kind), y + 11, 18, pane.faint, offer.kind);
    }

    // The page's scrollbar keeps twelve pixels at each end for its arrows.
    float shown = answers.h - pen.hair(), whole = found.size() * row + 2 * inset;
    if (whole > shown) pen.fill({answers.right() - 8, answers.y + pen.hair() + 12 + (shown - 24) * scroll / whole, 6, (shown - 24) * shown / whole}, 3, pane.lit);
}

void palette::draw(const Pen& still, float wide, float tall, const Picture& room, bool glass) {
    if (!state.wanted && state.open.at == 0) return;
    std::vector<const Offer*> found;
    auto look = [&] {
        found.clear();
        for (const auto& offer : offers) if (match(offer.name, state.words)) found.push_back(&offer);
    };
    look();

    float width = std::clamp(540 + (wide - 1366) * 0.253f, 540.0f, 680.0f), most = std::min(464.0f, tall * 0.43f);
    auto tallness = [&] { return line + std::min(most, still.hair() + 2 * inset + row * std::max<size_t>(1, found.size())); };
    // It opens at the height it needs, and only changes height once it's there.
    if (state.open.at < 0.05f) state.tall = {tallness(), 0, state.tall.pull};
    if (state.open.at == 1 && state.tall.at == 0) state.tall.at = tallness();
    motion::pull(state.open, state.wanted);
    motion::pull(state.tall, tallness());
    float at = state.open.at;
    if (at == 0) return;

    auto between = [&](float one, float other) { return one + (other - one) * at; };
    auto pen = still;
    pen.loose = at != 1 || state.tall.speed != 0;
    const auto& pane = pen.look.pane;
    auto from = place(wide);
    Box sheet{between(from.x, from.x + (from.w - width) / 2), between(from.y, std::max(64.0f, tall * 0.115f)), between(from.w, width), between(from.h, state.tall.at)};
    float round = between(from.h / 2, corner), shown = std::min(1.0f, at * 20), height = between(from.h, line);

    int first = pen.mark();
    pen.fill({0, 0, wide, tall}, 0, pane.dimming);
    pen.fade(first, at);
    first = pen.mark();
    shadow::draw(pen, sheet, round, pane.shadow);
    if (!glass) pen.fill(sheet, round, pane.solid);
    pen.fade(first, shown);
    if (glass) glass::draw(pen, sheet, {width, line + most}, round, shown, pane.glass);
    first = pen.mark();

    auto& io = ImGui::GetIO();
    ImGui::BeginDisabled(!state.wanted);
    float start = sheet.x + between(12, 20), middle = sheet.y + height / 2, grown = between(smaller, 1);
    int before = pen.mark();
    icon::draw(pen, "magnifying-glass", start - 2, middle - 10, 20, pane.dim);
    if (at != 1) pen.grow(before, {start + 8, middle}, (0.3f + 0.7f * grown / 0.765f) / iconGrown);

    before = pen.mark();
    Box typed{start + 28, middle - 12, sheet.right() - 16 - 60 - start - 28, 24};
    auto was = state.words;
    if (was.empty()) text::draw(pen, ::typed, typed.x, typed.y, 24, pane.faint, "Run a command");
    typing::line(pen, "command", {typed.x, sheet.y, typed.w, height}, typed, ::typed, pane.ink, false, state.words);
    if (at != 1) {
        pen.grow(before, {typed.x, middle}, grown);
        typing::sharpen(pen);
    }
    bool changed = state.words != was;
    // The typing goes on whatever else is pressed.
    if (typing::active("command")) state.given = false;
    else if (state.wanted && !io.MouseDown[0]) {
        // Dear ImGui selects the lot in a line it hasn't seen. Going back to it puts the caret after the words instead.
        if (state.given) typing::back({ImGui::GetID("command")});
        else typing::focus(ImGui::GetID("command"), true);
    }
    ImGui::EndDisabled();
    controls::key(pen, sheet.right() - 16, middle - 9, pane.key, pane.dim, fine, "Esc");

    if (changed) {
        look();
        state.at = 0;
        state.scroll = 0;
    }
    // The answers keep the width they'll have, and the sheet opens round them.
    Box answers{sheet.x, sheet.y + height, width, tallness() - line};
    int last = int(found.size()) - 1;
    float furthest = std::max(0.0f, (last + 1) * row + 2 * inset + pen.hair() - answers.h);
    if (state.wanted && last >= 0) {
        int old = state.at;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) state.at = state.at == last ? 0 : state.at + 1;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) state.at = state.at ? state.at - 1 : last;
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) state.at = std::min(last, state.at + 8);
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) state.at = std::max(0, state.at - 8);
        if (state.at != old) {
            float above = state.at ? inset + state.at * row - peek : 0, under = inset + (state.at + 1) * row + peek;
            state.scroll = std::clamp(state.scroll, under - answers.h + pen.hair(), above);
        }
        state.scroll = std::clamp(state.scroll - io.MouseWheel * notch, 0.0f, furthest);
    }

    auto over = [&](const Box& part) { return ImGui::IsMouseHoveringRect(pen.low(part), pen.high(part)); };
    float down = (io.MousePos.y / pen.scale - answers.y - pen.hair() - inset + state.scroll) / row;
    bool pointed = over(answers) && over(sheet) && down >= 0 && down <= last + 1 && last >= 0;
    // A row that arrives under a pointer at rest isn't pointed at.
    if (state.wanted && pointed && (io.MouseDelta.x || io.MouseDelta.y)) state.at = std::min(last, int(down));

    before = pen.mark();
    pen.list->PushClipRect(pen.low(sheet), pen.high(sheet), true);
    pen.list->PushClipRect(pen.low(answers), pen.high(answers), true);
    list(pen, answers, found, changed, room);
    pen.list->PopClipRect();
    pen.list->PopClipRect();
    float ready = std::clamp((at - 0.3f) / 0.65f, 0.0f, 1.0f);
    pen.fade(before, ready * ready * (3 - 2 * ready));

    const Shadow rim[] = {{1, 0, 0, pane.top, true}, {0, 0, 1, pane.rim, true}};
    shadow::draw(pen, sheet, round, rim);
    pen.fade(first, shown);

    // Nothing in the list does anything yet, so taking a row only shuts the box.
    bool taken = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) || (pointed && io.MouseReleased[0]);
    if (state.wanted && (taken || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || (io.MouseClicked[0] && !over(sheet)))) shut();
}
