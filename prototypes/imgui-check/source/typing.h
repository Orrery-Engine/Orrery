#pragma once
// A line of text that can be typed in. Dear ImGui keeps the letters, the keys, undo and the clipboard. The text, the caret, the
// selection and where a press lands are ours, since Dear ImGui measures letters its own way and only knows text that starts at the left.
#include "text.h"

namespace typing {
    // Starts Dear ImGui's frame. It takes three to move the caret to another line and be ready for every key there, and
    // drops what's typed meanwhile, so keys wait for it.
    void begin();
    // `box` is where a press lands, and `room` holds the text, one line of its style high. Unless it's being typed in, a press goes to
    // whatever was put over `box` before. Returns true when somebody has finished and may have changed `words`.
    bool line(const Pen& pen, const char* name, const Box& box, const Box& room, Style style, ImU32 colour, bool right, std::string& words);
    bool active(const char* name);
    // Call after a line has been shrunk, to put its caret back on whole pixels, as wide as it's meant to be.
    void sharpen(const Pen& pen);
    // Puts the caret in from the next frame, with everything selected, or where it was if it's to be kept.
    void focus(ImGuiID id, bool keep = false);
    // A line somebody was typing in, with its caret or selection, to go back to after another line has had the caret. Dear ImGui
    // only remembers the last one.
    struct Place {
        ImGuiID id = 0;
        std::string words;
        int from = 0, to = 0;
    };
    Place place();
    // Puts the caret back where it was, or at the end if the text has changed since.
    void back(const Place& place);
    // What's being typed, with the selection in square brackets or a bar for the caret, for scripts that check it.
    std::string shown();
}
