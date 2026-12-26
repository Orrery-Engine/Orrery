// A line of text that can be typed in, over Dear ImGui's InputTextEx. A comment says what each use
// of Dear ImGui's insides leans on. Those can break without a build error when it's updated, and
// tests/gpu/typing.cpp is there to catch it.
#include "ui/typing.h"

#include "ui/look.h"
#include "ui/word.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace orrery::ui {

using typing::Slot;

// Seconds by which a frame can come before its time. Dear ImGui's clock adds up floats, and a caret
// asked a hair early would ask for a second frame at once.
constexpr double early = 0.001;

// Pixels kept clear at each side of the room, for a caret or a letter that leans out of it.
constexpr float lean = 1;


// The line that has the caret.
struct Current {
    ImGuiID id = 0;
    std::string name;
    Box box; // on the screen, in its pixels

    // Until Dear ImGui has had one whole frame with the caret here. Before that it doesn't answer
    // to Ctrl+V and its like, as a line's shortcuts are listened for from the frame after it asks.
    bool fresh = false;

    // How far words longer than their room have gone left, in the page's pixels.
    float scroll = 0;

    // Whether the pointer is still down from a press in the line, what that press took, and how
    // many presses it was one of.
    bool held = false;
    Span pressed;
    int clicks = 0;

    // Whether that press takes all the words, and whether it does so only until it's a drag.
    bool whole = false;
    bool opening = false;

    // When the caret last moved, and where from and to. It stays lit for a while after that.
    double moved = 0;
    Span caret;
};

static Current now;


// A line that a popup took the caret from.
struct Left {
    ImGuiID id = 0;
    std::string words;
    Span caret;
    bool edited = false;
    ImGuiID place = 0; // where Tab goes on from
};

static Left left;

// Whether that line is still owed its caret, as a button is down.
static bool returning = false;

// Whether a control has said, since the frame began, that a button is down on it which may put the
// caret in a line.
static bool expected = false;

// Whether a control has had the button down on it since the button went down.
static bool held = false;

// How long the caret is lit, and when it wants its next frame.
static double half = 0;
static std::optional<double> next;


bool typing::active(const char* name) { return ImGui::GetActiveID() == ImGui::GetID(name); }


bool typing::busy() { return now.id != 0 && ImGui::GetActiveID() == now.id; }


bool typing::open(const char* name) {
    ImGuiID id = ImGui::GetID(name);
    // Leans on this being the item that's activated in the frame, and on InputTextEx taking its
    // words from whoever draws it in that frame alone.
    bool given = ImGui::GetCurrentContext()->NavActivateId == id;

    return active(name) || given || left.id == id;
}


void typing::expect() { expected = true; }


void typing::hold() { held = true; }


void typing::focus(ImGuiID id, bool keep) {
    // Leans on ActivateItemByID asking for the next frame, and on a line asked this way selecting
    // everything unless it's told to keep its state.
    ImGui::ActivateItemByID(id);
    if (keep) {
        ImGui::GetCurrentContext()->NavNextActivateFlags = ImGuiActivateFlags_TryToPreserveState;
    }
}


void typing::leave() {
    left = {};

    if (busy()) {
        const ImGuiInputTextState* state = ImGui::GetInputTextState(now.id);
        left = {now.id, state->TextA.Data, now.caret, ImGui::GetCurrentContext()->ActiveIdHasBeenEditedBefore};
    }

    left.place = ImGui::GetCurrentContext()->NavId;
    ImGui::ClearActiveID();
}


// Puts things back as they were before the popup.
static void restore() {
    returning = false;
    ImGui::GetCurrentContext()->NavId = left.place;
    if (left.id) {
        typing::focus(left.id);
    }
}


void typing::back() {
    ImGui::ClearActiveID();
    // The popup's own line may have asked for the caret earlier in this frame.
    ImGui::GetCurrentContext()->NavNextActivateId = 0;

    // Dear ImGui takes the caret out of any line when a button that went down beside every control
    // comes up, so a popup that's shut by a press waits for that. The keys wait along with it.
    returning = ImGui::GetIO().MouseDown[ImGuiMouseButton_Left];
    if (returning) {
        expect();
    } else {
        restore();
    }
}


std::optional<typing::Place> typing::place() {
    ImGuiInputTextState* state = busy() ? ImGui::GetInputTextState(now.id) : nullptr;
    if (!state) {
        return std::nullopt;
    }

    const char* words = state->GetText();
    auto letters = [&](int byte) { return ImTextCountCharsFromUtf8(words, words + byte); };

    return Place{now.name, words, letters(now.caret.from), letters(now.caret.to)};
}


std::optional<Box> typing::arrived() { return busy() && now.fresh ? std::optional(now.box) : std::nullopt; }


void typing::pace(double blink) { half = blink; }


std::optional<double> typing::rest() { return moving() ? std::optional(0.0) : next; }


bool typing::moving() {
    // Tab takes a frame to look for the next line and another to put the caret there, and focus
    // takes the second alone. If Dear ImGui comes to take longer, keys typed quickly after Tab are
    // lost.
    const ImGuiContext& imgui = *ImGui::GetCurrentContext();

    return imgui.NavNextActivateId != 0 || imgui.NavMoveSubmitted || imgui.NavMoveScoringItems || now.fresh;
}


bool typing::pressed() { return expected || (busy() && now.held); }


bool typing::holding() {
    // It goes on after Escape has made the control let go, until the button is up.
    return held && !pressed() && ImGui::GetIO().MouseDown[ImGuiMouseButton_Left];
}


bool typing::outside() {
    ImVec2 pointer = ImGui::GetIO().MousePos;
    bool across = pointer.x >= now.box.x && pointer.x < now.box.right();
    bool down = pointer.y >= now.box.y && pointer.y < now.box.bottom();

    return !across || !down;
}


void typing::begin() {
    now.fresh = false;
    expected = false;
    held = held && ImGui::GetIO().MouseDown[ImGuiMouseButton_Left];
    next.reset();

    if (returning && ImGui::GetIO().MouseDown[ImGuiMouseButton_Left]) {
        expect();
    } else if (returning) {
        restore();
    }

    // Whatever took the caret out, the line starts afresh if it gets it back.
    if (!busy()) {
        now = {};
    }
}


void typing::end() {
    // The line hands over its words the next time it's drawn, which InputTextEx does for one that
    // has lost the caret to anything.
    ImGui::ClearActiveID();
}


// Grows a string to what InputTextEx needs, as Dear ImGui's own imgui_stdlib does.
static int grow(ImGuiInputTextCallbackData* asked) {
    auto& words = *static_cast<std::string*>(asked->UserData);
    words.resize(size_t(asked->BufTextLen));
    asked->Buf = words.data();
    return 0;
}


// Dear ImGui's part of a line, which hears the keys and shows nothing. It's given the words and
// gives back what they have become.
static std::string hear(const Pen& pen, const char* name, const Box& box, std::string words) {
    ImVec2 low = pen.low(box);
    ImVec2 high = pen.high(box);
    ImGui::SetCursorScreenPos(low);

    // Nothing in a colour that can't be seen is put in Dear ImGui's list.
    constexpr ImGuiCol unseen[] = {
        ImGuiCol_Text, ImGuiCol_FrameBg, ImGuiCol_TextSelectedBg, ImGuiCol_InputTextCursor, ImGuiCol_NavCursor,
    };
    for (ImGuiCol each : unseen) {
        ImGui::PushStyleColor(each, IM_COL32_BLACK_TRANS);
    }

    ImGuiInputTextFlags flags = ImGuiInputTextFlags_NoHorizontalScroll | ImGuiInputTextFlags_CallbackResize;
    int room = int(words.capacity()) + 1;
    ImGui::InputTextEx(name, nullptr, words.data(), room, {high.x - low.x, high.y - low.y}, flags, grow, &words);

    ImGui::PopStyleColor(int(std::size(unseen)));
    return words;
}


// Starts typing in the line that has just got the caret.
static void enter(ImGuiInputTextState& state, ImGuiID id, const char* name) {
    now = {.id = id, .name = name, .fresh = true, .moved = ImGui::GetTime()};
    // Nowhere, so that the caret counts as having moved to wherever it is.
    now.caret = {-1, -1};

    if (left.id != id) {
        return;
    }

    // Dear ImGui remembers one line, and the popup's has taken its place. So it has begun this one
    // afresh, and has to be told of the selection and that the words aren't what the line held.
    Left was = std::exchange(left, {});
    state.SetSelection(was.caret.from, was.caret.to);
    state.EditedBefore = was.edited;
    ImGui::GetCurrentContext()->ActiveIdHasBeenEditedBefore = was.edited;
}


// Dear ImGui has already moved its caret for the pointer, by its own widths. This puts it where the
// pointer is by ours, which is this far across from the first letter in the page's pixels. Leans on
// InputTextEx doing it before it returns, and not in the next frame.
static void point(const Pen& pen, ImGuiInputTextState& state, const Slot& slot, const std::string& words, float x) {
    const ImGuiIO& io = ImGui::GetIO();
    Style style = slot.style;

    auto taken = [&]() -> Span {
        if (now.clicks > 2 || now.whole) {
            return {0, int(words.size())};
        }

        int gap = text::at(style, words, x);
        if (now.clicks < 2) {
            return {gap, gap};
        }

        // The nearest gap can be the one after the letter that's under the pointer.
        bool after = text::until(style, words, gap) > x;
        return word::around(words, after ? word::before(words, gap) : gap);
    };

    if (io.MouseClicked[ImGuiMouseButton_Left] && ImGui::IsItemHovered()) {
        now.held = true;
        now.clicks = io.KeyShift ? 1 : io.MouseClickedCount[ImGuiMouseButton_Left];

        // The press that puts the caret in takes everything, so that typing writes over it, unless
        // it turns out to be a drag across some of the letters.
        now.opening = now.fresh && now.clicks == 1;
        bool beside = x < 0 || x > text::width(style, words);
        now.whole = slot.whole && !io.KeyShift && (now.clicks == 2 || beside);

        // With Shift the selection goes on from where it was begun.
        int begun = std::max(now.caret.from, 0);
        now.pressed = io.KeyShift ? Span{begun, begun} : taken();
    }

    if (!now.held) {
        return;
    }
    // The frame that hears the release goes on, as a slow one hears the pointer's last move in it.
    now.held = io.MouseDown[ImGuiMouseButton_Left];

    // Measured on the screen, as a long line scrolls under the pointer when it's all taken.
    float across = (io.MousePos.x - io.MouseClickedPos[ImGuiMouseButton_Left].x) / pen.scale;
    now.opening = now.opening && std::abs(across) < look::slack;
    if (now.opening) {
        state.SetSelection(0, int(words.size()));
        return;
    }

    Span here = taken();
    if (here.from < now.pressed.from) {
        state.SetSelection(now.pressed.to, here.from);
    } else {
        state.SetSelection(now.pressed.from, std::max(here.to, now.pressed.to));
    }
}


// Whether the caret is lit now. It asks for a frame when that changes next.
static bool lit() {
    if (half <= 0) {
        return true;
    }

    double since = ImGui::GetTime() - now.moved;
    double turns = std::floor((since + early) / half);
    next = (turns + 1) * half - since;

    return std::fmod(turns, 2) == 0;
}


// How wide the caret is, in the page's pixels. At 150% it's two of the screen's. Chrome's was two in
// the picture of the dark page and one in the light, and two is easier to find.
static float thick(const Pen& pen) { return std::max(1.0f, std::round(pen.scale)) / pen.scale; }


// Draws the words from here, with what's selected over them or else the caret.
static void draw(const Pen& pen, const Slot& slot, const std::string& words, float start) {
    const Box& room = slot.room;
    float wide = thick(pen);
    Box clip{room.x - lean, slot.box.y, room.w + 2 * lean, slot.box.h};

    pen.list->PushClipRect(pen.low(clip), pen.high(clip), true);
    text::draw(pen, slot.style, start, room.y, room.h, slot.colour, words);

    auto [first, last] = std::minmax(now.caret.from, now.caret.to);
    if (first != last) {
        float from = start + text::until(slot.style, words, first);
        float to = start + text::until(slot.style, words, last);
        Box taken{from, room.y, to - from, room.h};

        pen.fill(taken, 0, pen.look.chosen);
        pen.list->PushClipRect(pen.low(taken), pen.high(taken), true);
        text::draw(pen, slot.style, start, room.y, room.h, look::onChosen, words);
        pen.list->PopClipRect();
    } else if (lit()) {
        // On the whole pixel it starts in, and never past the room, so at the end of the words it
        // lies on the last letter's edge.
        float place = std::min(start + text::until(slot.style, words, now.caret.to), room.right() - wide);
        float tall = text::tall(slot.style);
        float whole = std::floor(place * pen.scale) / pen.scale;

        pen.fill({whole, room.y + (room.h - tall) / 2, wide, tall}, 0, slot.colour);
    }

    pen.list->PopClipRect();
}


typing::Line typing::line(const Pen& pen, const char* name, const Slot& slot, const std::string& words) {
    ImGuiID id = ImGui::GetID(name);
    const Box& room = slot.room;

    // One that a popup took the caret from goes on showing what was typed.
    bool waiting = left.id == id;
    const std::string& given = waiting ? left.words : words;

    std::string heard = hear(pen, name, slot.box, given);
    // Escape put the old words back, and whoever draws the line has the value.
    bool dropped = ImGui::IsKeyPressed(ImGuiKey_Escape);
    bool done = ImGui::IsItemDeactivatedAfterEdit() && !dropped && !waiting;

    ImGuiInputTextState* state = ImGui::GetActiveID() == id ? ImGui::GetInputTextState(id) : nullptr;
    if (!state) {
        const std::string& shown = done ? heard : given;
        std::string fits = text::fit(slot.style, shown, room.w);
        float wide = text::width(slot.style, fits);
        float start = slot.right ? room.right() - wide : room.x;
        // Only where there's no room for the dots alone.
        bool over = wide > room.w;

        if (over) {
            pen.list->PushClipRect(pen.low(room), pen.high(room), true);
        }
        text::draw(pen, slot.style, start, room.y, room.h, slot.colour, fits);
        if (over) {
            pen.list->PopClipRect();
        }

        return {shown, done};
    }

    if (now.id != id) {
        enter(*state, id, name);
    }

    ImVec2 low = pen.low(slot.box);
    ImVec2 high = pen.high(slot.box);
    now.box = {low.x, low.y, high.x - low.x, high.y - low.y};

    // The caret needs some of the room to itself at the end of a long line.
    float own = thick(pen);
    float over = text::width(slot.style, heard) - room.w;
    bool against = slot.right && over < 0;
    float start = against ? room.x - over : room.x - now.scroll;
    point(pen, *state, slot, heard, ImGui::GetIO().MousePos.x / pen.scale - start);

    Span caret{state->GetCursorPos(), state->GetCursorPos()};
    if (state->HasSelection()) {
        caret.from = state->GetSelectionStart();
    }
    if (caret != now.caret || ImGui::IsItemEdited()) {
        now.moved = ImGui::GetTime();
    }
    now.caret = caret;

    // Scrolled no further than it takes to have the caret in the room.
    float at = text::until(slot.style, heard, caret.to);
    now.scroll = std::clamp(now.scroll, at + own - room.w, at);
    now.scroll = std::clamp(now.scroll, 0.0f, std::max(over + own, 0.0f));
    if (!against) {
        start = room.x - now.scroll;
    }

    draw(pen, slot, heard, start);
    return {heard, false};
}

} // namespace orrery::ui
