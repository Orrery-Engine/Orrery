// Opening, placing and fading the one popup, and who has the keys meanwhile. What it leans on in
// Dear ImGui is said where it's used, and tests/gpu/lists.cpp is there to catch a change in it.
#include "ui/popup.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/shadow.h"
#include "ui/typing.h"

#include <imgui_internal.h>

#include <algorithm>

namespace orrery::ui {

using popup::Place;

// The space between a popup and what opened it, and the least between it and the window's sides.
constexpr float apart = 6;
constexpr float margin = 8;

// How much of its size a popup has as it starts to grow.
constexpr float seed = 0.96f;


// The one that's open or on its way out. It has no name when there's none.
struct Popup {
    std::string name;
    Box from;
    bool open = false;
    bool fresh = false;        // whether it has yet to be drawn
    std::optional<Box> window; // the window it was last drawn in
};

static Popup now;


// Where a popup's drawing began in its list, and how it's to be shrunk and faded once it's done.
struct Drawn {
    ImDrawList* list = nullptr;
    int corner = 0;
    int command = 0;
    ImVec2 origin; // on the screen, and stays put while the rest grows
    float grown = 1;
    float clear = 1;
};

static Drawn drawn;


void popup::open(const char* name, const Box& from) {
    // The line of a popup that's open isn't the one to give the keys back to.
    if (now.open) {
        ImGui::ClearActiveID();
    } else {
        typing::leave();
    }

    // One that's still on its way out turns round from where it is.
    if (now.name != name) {
        now = {};
        now.name = name;
        now.fresh = true;
    }
    now.from = from;
    now.open = true;
    now.window.reset();
}


void popup::shut() {
    if (!now.open) {
        return;
    }

    now.open = false;
    // hear took it, and it would be taken for one more frame.
    ImGui::SetKeyOwner(ImGuiKey_Tab, ImGuiKeyOwner_NoOwner);
    typing::back();
}


bool popup::shown(const char* name) { return now.open && now.name == name; }


bool popup::shown() { return now.open; }


std::optional<std::string> popup::which() { return now.open ? std::optional(now.name) : std::nullopt; }


Place popup::place(const Box& from, float width, float height, const Box& window) {
    float left = std::max(window.x + margin, std::min(from.x, window.right() - width - margin));
    float under = from.bottom() + apart;
    bool over = under + height >= window.bottom();

    // In a window too low for it either way it covers what opened it, and stays inside.
    float top = over ? std::max(window.y + margin, from.y - apart - height) : under;
    return {{left, top, width, height}, over};
}


float popup::tallest(const Box& from, const Box& window) {
    float under = window.bottom() - margin - from.bottom() - apart;
    float over = from.y - apart - margin - window.y;

    return std::max(under, over);
}


float popup::room(float padding, const Box& window) { return tallest(now.from, window) - 2 * padding; }


void popup::hear(const Pen& pen, const Box& panel) {
    if (!now.open) {
        return;
    }

    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsMouseHoveringRect(pen.low(panel), pen.high(panel), false)) {
        shut();
        return;
    }

    // In the middle of a drag Escape is for the control that's held.
    ImGuiID owner = ImGui::GetID("popup");
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !typing::holding()) {
        shut();
        // Held a moment too long it would repeat, and the line that gets the caret back would take
        // that for an Esc of its own and drop what was typed.
        ImGui::SetKeyOwner(ImGuiKey_Escape, owner, ImGuiInputFlags_LockUntilRelease);
        return;
    }

    // Leans on Dear ImGui looking for the next line only when nobody owns Tab, and on a key that's
    // up keeping its owner for one frame.
    ImGui::SetKeyOwner(ImGuiKey_Tab, owner);

    // A control behind that's switched off still counts as the one under the pointer, and Dear
    // ImGui gives a frame no second one. The popup would be dead wherever it covers one.
    ImGui::GetCurrentContext()->HoveredId = 0;
}


void popup::keep(const char* line) {
    if (!now.open || typing::active(line)) {
        return;
    }

    // Dear ImGui keeps the caret out of every line until the button is let go, so the keys wait
    // too.
    if (ImGui::GetIO().MouseDown[ImGuiMouseButton_Left]) {
        typing::expect();
    } else {
        typing::focus(ImGui::GetID(line), true);
    }
}


std::optional<popup::Pane> popup::begin(const Pen& pen, const char* name, float width, float height, float padding, const Box& window) {
    if (now.name != name) {
        return std::nullopt;
    }

    // What opened it has moved with the window's side, and it would be left behind.
    if (now.window && (now.window->w != window.w || now.window->h != window.h)) {
        shut();
    }
    now.window = window;

    auto [box, over] = place(now.from, width + 2 * padding, height + 2 * padding, window);
    hear(pen, box);

    ImGui::PushID(name);
    ImGuiID size = ImGui::GetID("size");
    ImGuiID fade = ImGui::GetID("fade");
    ImGui::PopID();

    // A value is at its goal the first time it's asked for, so it's asked to be shut first.
    if (now.fresh) {
        motion::ease(size, 0, look::fade, motion::quick);
        motion::ease(fade, 0, look::fade);
        now.fresh = false;
    }
    float goal = now.open ? 1.0f : 0.0f;
    float larger = motion::ease(size, goal, look::fade, motion::quick);
    float clear = motion::ease(fade, goal, look::fade);

    if (!now.open && larger <= 0 && clear <= 0) {
        now = {};
        return std::nullopt;
    }

    // A command of its own, so that end changes nothing drawn before it.
    pen.list->AddDrawCmd();
    drawn = {
        .list = pen.list,
        .corner = pen.list->VtxBuffer.Size,
        .command = pen.list->CmdBuffer.Size - 1,
        .origin = pen.low({box.x, over ? box.bottom() : box.y, 0, 0}),
        .grown = seed + (1 - seed) * larger,
        .clear = clear,
    };

    pen.fill(box, look::wide, pen.look.raised);
    shadow::draw(pen, box, look::wide, pen.look.lifted);

    ImGui::BeginDisabled(!now.open);
    return Pane{pen, box.inset(padding)};
}


// A colour with this much of it left.
static ImU32 faded(ImU32 colour, float share) {
    float alpha = float(colour >> IM_COL32_A_SHIFT) * share;

    return (colour & ~IM_COL32_A_MASK) | ImU32(alpha + 0.5f) << IM_COL32_A_SHIFT;
}


void popup::end() {
    ImGui::EndDisabled();
    if (drawn.grown >= 1 && drawn.clear >= 1) {
        return;
    }

    // It's shrunk once it's drawn, as a browser does. Letters have one size each, and drawn at
    // another they'd be laid out afresh in every frame.
    ImVec2 origin = drawn.origin;
    auto across = [&](float x) { return origin.x + (x - origin.x) * drawn.grown; };
    auto down = [&](float y) { return origin.y + (y - origin.y) * drawn.grown; };
    ImDrawList& list = *drawn.list;

    for (int index = drawn.corner; index < list.VtxBuffer.Size; index++) {
        ImDrawVert& corner = list.VtxBuffer[index];
        corner.pos = {across(corner.pos.x), down(corner.pos.y)};
        corner.col = faded(corner.col, drawn.clear);
    }

    for (int index = drawn.command; index < list.CmdBuffer.Size; index++) {
        ImVec4& clip = list.CmdBuffer[index].ClipRect;
        clip = {across(clip.x), down(clip.y), across(clip.z), down(clip.w)};
    }

    shadow::move(list, drawn.command, origin, drawn.grown, drawn.clear);
    // Whatever's drawn next has the window's own edges again.
    list.AddDrawCmd();
}

} // namespace orrery::ui
