// Holding input back around a new frame. A mistake here loses a digit and says nothing, and so can
// an update of Dear ImGui. "keys typed straight after Tab all reach the next field" and the tests
// after it in tests/gpu/typing.cpp are there to catch both.
#include "ui/queue.h"

#include "ui/typing.h"

#include <imgui_internal.h>

namespace orrery::ui {

// Whether the press at the front of the queue has had the line before it finished. A popup's line
// takes the caret back at once, and the press would wait for it for ever.
static bool finished = false;


// Whether an input came from the keyboard.
static bool keyed(const ImGuiInputEvent& event) { return event.Type == ImGuiInputEventType_Key || event.Type == ImGuiInputEventType_Text; }


// Whether a key is Ctrl, Shift or Alt. Each comes twice, once as itself and once as a flag.
static bool modifier(ImGuiKey key) { return (key & ImGuiMod_Mask_) || ImGui::IsLRModKey(key); }


// Drops what was typed ahead of the button's release, all but Escape. Ctrl and its like stay, as
// they do nothing by themselves and can still be down afterwards, and so does a key let go, which
// could have been pressed before the button was.
static void drop(ImVector<ImGuiInputEvent>& events) {
    ImVector<ImGuiInputEvent> kept;
    bool down = true;

    for (const ImGuiInputEvent& event : events) {
        bool key = event.Type == ImGuiInputEventType_Key;
        bool stays = key && (!event.Key.Down || event.Key.Key == ImGuiKey_Escape || modifier(event.Key.Key));

        if (!down || !keyed(event) || stays) {
            kept.push_back(event);
        }
        if (event.Type == ImGuiInputEventType_MouseButton && !event.MouseButton.Down) {
            down = false;
        }
    }

    events.swap(kept);
}


// Brings what the pointer did to the front of the queue, as far as the button's next change, and
// gives back how many inputs that is. The keys wait behind it for the line that the button's press
// is going to open, or for where it leaves the caret.
static int released(ImVector<ImGuiInputEvent>& events) {
    ImVector<ImGuiInputEvent> pointer;
    ImVector<ImGuiInputEvent> later;
    bool changed = false;

    for (const ImGuiInputEvent& event : events) {
        bool first = !changed && !keyed(event);
        (first ? pointer : later).push_back(event);
        changed = changed || event.Type == ImGuiInputEventType_MouseButton;
    }

    int count = pointer.Size;
    for (const ImGuiInputEvent& event : later) {
        pointer.push_back(event);
    }
    events.swap(pointer);

    return count;
}


// How many inputs from the front of the queue one frame can answer: a key's press and what it
// types, and never a second key's. Dear ImGui puts keys pressed together in one frame, where a line
// answers only one of them, and a key pressed along with Tab would reach the line that's being
// left.
static int answered(const ImVector<ImGuiInputEvent>& events) {
    bool pressed = false;
    bool written = false;

    for (int index = 0; index < events.Size; index++) {
        const ImGuiInputEvent& event = events[index];

        if (event.Type == ImGuiInputEventType_Text) {
            written = true;
        }

        if (event.Type == ImGuiInputEventType_Key) {
            if (pressed || written) {
                return index;
            }

            // Ctrl, Shift and Alt come ahead of the key they go with.
            pressed = event.Key.Down && !modifier(event.Key.Key);
        }

        // A press outside the line that's being typed in waits for that line to be finished.
        // Otherwise a control drawn ahead of the line would answer the press before the typed value
        // is in.
        bool press = event.Type == ImGuiInputEventType_MouseButton && event.MouseButton.Down;
        if (press && !finished && typing::busy() && (index > 0 || typing::outside())) {
            return index;
        }

        // What comes after a press may have to wait for its release, which is only known once the
        // control under it has had a frame. And a release can open a popup, whose line gets the
        // caret in a later frame than this one.
        if (event.Type == ImGuiInputEventType_MouseButton) {
            return index + 1;
        }
    }

    return events.Size;
}


bool queue::waiting() {
    for (const ImGuiInputEvent& event : ImGui::GetCurrentContext()->InputEventsQueue) {
        if (!typing::pressed() || !keyed(event)) {
            return true;
        }
    }

    return false;
}


void queue::begin() {
    // The queue is Dear ImGui's own. This leans on NewFrame reading it once, from the front, and
    // leaving in it what it hasn't got to.
    ImVector<ImGuiInputEvent>& events = ImGui::GetCurrentContext()->InputEventsQueue;

    if (typing::holding()) {
        drop(events);
    }

    bool moving = typing::moving();
    int ready = 0;
    if (!moving) {
        ready = typing::pressed() ? released(events) : answered(events);
    }

    ImVector<ImGuiInputEvent> later;
    for (int index = ready; index < events.Size; index++) {
        later.push_back(events[index]);
    }
    events.resize(ready);

    // Whether the line or the control that was used last is still being drawn. Before anything has
    // been used Dear ImGui names the first there is, and Tab would skip it.
    ImGuiContext& imgui = *ImGui::GetCurrentContext();
    bool kept = imgui.NavIdIsAlive && imgui.LastActiveId != 0;

    typing::begin();
    ImGui::NewFrame();

    // With no caret anywhere Dear ImGui has Tab open the line that was used last, which is the one
    // that Enter has just shut, with the caret at its end. This turns it into a Tab from there to
    // the next. It leans on NewFrame asking for a direction of 0 and on the answer being looked for
    // while the frame is drawn.
    if (imgui.NavMoveSubmitted && imgui.NavTabbingDir == 0 && kept) {
        imgui.NavTabbingDir = 1;
    }

    // Nothing is ahead of the press but the line that it finishes.
    bool press = !later.empty() && later[0].Type == ImGuiInputEventType_MouseButton;
    if (!moving && ready == 0 && press) {
        typing::end();
        finished = true;
    } else if (ready > 0) {
        finished = false;
    }

    // They go back at once and behind what NewFrame left. A key let go is only noticed when its
    // press can be seen in the queue.
    for (const ImGuiInputEvent& event : later) {
        events.push_back(event);
    }
}

} // namespace orrery::ui
