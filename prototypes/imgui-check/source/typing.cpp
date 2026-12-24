#include "typing.h"
#include "look.h"
#include "motion.h"
#include <cwctype>
#include <imgui_internal.h>
#include <windows.h>

// The most bytes a line holds. A guess, far past any number and any command.
static constexpr int limit = 256;

struct Span {
    int from, to;
    bool operator==(const Span&) const = default;
};

// The one line being typed in. There's never more than one caret.
static struct {
    ImGuiID id;
    // True until Dear ImGui has had one whole frame with the caret here. Before that it doesn't answer to Ctrl+V and its like.
    bool fresh;
    // How far text longer than its room has gone left, in the page's pixels.
    float scroll;
    // Whether the pointer is still down from a press in the line, what that press took, and whether it takes letters, words or the lot.
    bool held;
    Span pressed;
    int clicks;
    // When the caret last moved, and where to. It stays lit for a moment after that.
    double moved;
    Span caret;
} now;

// The line that's about to get the caret back.
static typing::Place again;

// The first of the caret's four corners in the list, when the last line drawn had a lit one.
static int corner = -1;

void typing::begin() {
    auto& queue = ImGui::GetCurrentContext()->InputEventsQueue;
    const auto& imgui = *ImGui::GetCurrentContext();
    ImVector<ImGuiInputEvent> waiting;
    if (imgui.NavNextActivateId || imgui.NavMoveSubmitted || imgui.NavMoveScoringItems || now.fresh) waiting.swap(queue);
    now.fresh = false;
    ImGui::NewFrame();
    // They go back at once, because a key let go is only noticed beside its press.
    if (waiting.Size) waiting.swap(queue);
}

bool typing::active(const char* name) { return ImGui::GetActiveID() == ImGui::GetID(name); }

void typing::focus(ImGuiID id, bool keep) {
    ImGui::ActivateItemByID(id);
    if (keep) ImGui::GetCurrentContext()->NavNextActivateFlags = ImGuiActivateFlags_TryToPreserveState;
}

typing::Place typing::place() {
    Place place{ImGui::GetActiveID()};
    if (auto state = place.id && place.id == now.id ? ImGui::GetInputTextState(place.id) : nullptr) {
        place.words = state->GetText();
        place.from = now.caret.from;
        place.to = now.caret.to;
    }
    return place;
}

void typing::back(const Place& place) {
    focus(place.id);
    again = place;
}

// The word at `x`, as Chrome takes it: letters and figures together with a point between two figures, and any other mark by itself.
static Span word(Style style, const std::string& words, float x) {
    struct Letter {
        unsigned code;
        int from, to;
    };
    std::vector<Letter> letters;
    int under = 0;
    for (int from = 0; from < int(words.size());) {
        Letter letter{0, from, 0};
        letter.to = from += ImTextCharFromUtf8(&letter.code, words.c_str() + from, nullptr);
        if (text::until(style, words, letter.from) <= x) under = int(letters.size());
        letters.push_back(letter);
    }
    if (letters.empty()) return {0, 0};

    auto figure = [&](int index) { return index >= 0 && index < int(letters.size()) && letters[index].code >= '0' && letters[index].code <= '9'; };
    auto joins = [&](int index) {
        return std::iswalnum(wint_t(letters[index].code)) || letters[index].code == '_' || (letters[index].code == '.' && figure(index - 1) && figure(index + 1));
    };
    int first = under, last = under;
    if (joins(under)) {
        while (first > 0 && joins(first - 1)) first--;
        while (last + 1 < int(letters.size()) && joins(last + 1)) last++;
    }
    return {letters[first].from, letters[last].to};
}

// Dear ImGui has already moved its caret for the pointer, by its own widths. This puts it where the pointer is by ours.
static void point(ImGuiInputTextState& state, Style style, const std::string& words, float x) {
    auto& io = ImGui::GetIO();
    auto taken = [&]() -> Span {
        if (now.clicks > 2) return {0, int(words.size())};
        if (now.clicks == 2) return word(style, words, x);
        int at = text::at(style, words, x);
        return {at, at};
    };
    if (io.MouseClicked[0] && ImGui::IsItemHovered()) {
        now.held = true;
        now.clicks = io.KeyShift ? 1 : io.MouseClickedCount[0];
        // With Shift the selection runs on from where it began.
        now.pressed = io.KeyShift ? Span{now.caret.from, now.caret.from} : taken();
    }
    now.held = now.held && io.MouseDown[0];
    if (!now.held) return;
    auto here = taken();
    if (here.from < now.pressed.from) state.SetSelection(now.pressed.to, here.from);
    else state.SetSelection(now.pressed.from, std::max(here.to, now.pressed.to));
}

bool typing::line(const Pen& pen, const char* name, const Box& box, const Box& room, Style style, ImU32 colour, bool right, std::string& words) {
    auto id = ImGui::GetID(name);
    corner = -1;
    char letters[limit];
    ImStrncpy(letters, words.c_str(), limit);
    ImGui::SetCursorScreenPos(pen.low(box));
    // Nothing in a colour that can't be seen is put in Dear ImGui's list.
    static constexpr ImGuiCol unseen[] = {ImGuiCol_Text, ImGuiCol_FrameBg, ImGuiCol_TextSelectedBg, ImGuiCol_InputTextCursor, ImGuiCol_NavCursor};
    for (auto each : unseen) ImGui::PushStyleColor(each, IM_COL32_BLACK_TRANS);
    ImGui::InputTextEx(name, nullptr, letters, limit, {box.w * pen.scale, box.h * pen.scale}, ImGuiInputTextFlags_NoHorizontalScroll);
    ImGui::PopStyleColor(IM_COUNTOF(unseen));
    bool done = ImGui::IsItemDeactivatedAfterEdit();
    words = letters;

    float wide = text::width(style, words), over = wide - room.w;
    auto state = ImGui::GetActiveID() == id ? ImGui::GetInputTextState(id) : nullptr;
    if (!state) {
        if (now.id == id) now = {};
        if (over > 0) pen.list->PushClipRect(pen.low(room), pen.high(room), true);
        text::draw(pen, style, right && over < 0 ? room.right() - wide : room.x, room.y, room.h, colour, words);
        if (over > 0) pen.list->PopClipRect();
        return done;
    }

    if (now.id != id) {
        now = {.id = id, .fresh = true, .moved = motion::now(), .caret = {-1, -1}};
        // Dear ImGui has just selected the lot, as it does for any line it has forgotten.
        if (again.id == id) {
            bool same = again.words == state->GetText();
            state->SetSelection(same ? again.from : state->TextLen, same ? again.to : state->TextLen);
        }
        again = {};
    }
    // The caret needs a pixel of the room to itself at the end of a long line.
    float hair = pen.hair(), left = right && over < 0 ? room.right() - wide : room.x - now.scroll;
    point(*state, style, words, ImGui::GetIO().MousePos.x / pen.scale - left);
    Span caret{state->GetSelectionStart(), state->GetCursorPos()};
    if (!state->HasSelection()) caret.from = caret.to;
    if (caret != now.caret || ImGui::IsItemEdited()) now.moved = motion::now();
    now.caret = caret;
    float at = text::until(style, words, caret.to);
    now.scroll = over + hair > 0 ? std::clamp(std::clamp(now.scroll, at + hair - room.w, at), 0.0f, over + hair) : 0;
    if (over >= 0) left = room.x - now.scroll;

    pen.list->PushClipRect(pen.low({room.x - 1, box.y, room.w + 2, box.h}), pen.high({room.x - 1, box.y, room.w + 2, box.h}), true);
    text::draw(pen, style, left, room.y, room.h, colour, words);
    if (state->HasSelection()) {
        float from = left + text::until(style, words, std::min(caret.from, caret.to)), to = left + text::until(style, words, std::max(caret.from, caret.to));
        Box taken{from, room.y, to - from, room.h};
        pen.fill(taken, 0, pen.look.chosen);
        pen.list->PushClipRect(pen.low(taken), pen.high(taken), true);
        text::draw(pen, style, left, room.y, room.h, IM_COL32_WHITE, words);
        pen.list->PopClipRect();
    } else {
        // Windows says how long a caret is lit and how long it's dark, and one set not to blink is lit for ever.
        UINT blink = GetCaretBlinkTime();
        double half = blink / 1000.0, since = motion::now() - now.moved;
        bool dark = blink != INFINITE && std::fmod(since, 2 * half) >= half;
        if (blink != INFINITE) motion::wake(half - std::fmod(since, half));
        // It's drawn on the whole pixel it starts in, and never past the room, so at the end it lies on the last letter's edge.
        float place = std::floor(std::min(left + at, room.right() - hair) * pen.scale) / pen.scale;
        if (!dark) {
            corner = pen.mark();
            pen.fill({place, room.y, hair, text::tall(style)}, 0, colour);
        }
    }
    pen.list->PopClipRect();
    return done;
}

// A rectangle narrower than a pixel is lost when it falls between two pixels' middles.
void typing::sharpen(const Pen& pen) {
    if (corner < 0) return;
    auto* at = &pen.list->VtxBuffer[corner];
    float left = std::floor((at[0].pos.x + at[1].pos.x) / 2), right = left + pen.hair() * pen.scale;
    at[0].pos.x = at[3].pos.x = left;
    at[1].pos.x = at[2].pos.x = right;
}

std::string typing::shown() {
    auto state = now.id ? ImGui::GetInputTextState(now.id) : nullptr;
    if (!state) return "nothing";
    std::string words = state->GetText();
    auto [low, high] = std::minmax(now.caret.from, now.caret.to);
    if (low == high) return words.insert(size_t(low), "|");
    return words.insert(size_t(high), "]").insert(size_t(low), "[");
}
