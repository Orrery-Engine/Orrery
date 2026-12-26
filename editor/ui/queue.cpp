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

            // Ctrl, Shift and Alt come ahead of the key they go with, and each comes twice, once as
            // itself and once as a flag.
            ImGuiKey key = event.Key.Key;
            bool modifier = (key & ImGuiMod_Mask_) || ImGui::IsLRModKey(key);
            pressed = event.Key.Down && !modifier;
        }

        // A press outside the line that's being typed in waits for that line to be finished.
        // Otherwise a control drawn ahead of the line would answer the press before the typed value
        // is in.
        bool press = event.Type == ImGuiInputEventType_MouseButton && event.MouseButton.Down;
        if (press && !finished && typing::busy() && (index > 0 || typing::outside())) {
            return index;
        }
    }

    return events.Size;
}


void queue::begin() {
    // The queue is Dear ImGui's own. This leans on NewFrame reading it once, from the front, and
    // leaving in it what it hasn't got to.
    ImVector<ImGuiInputEvent>& events = ImGui::GetCurrentContext()->InputEventsQueue;

    bool moving = typing::moving();
    int ready = moving ? 0 : answered(events);

    ImVector<ImGuiInputEvent> later;
    for (int index = ready; index < events.Size; index++) {
        later.push_back(events[index]);
    }
    events.resize(ready);

    typing::begin();
    ImGui::NewFrame();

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
