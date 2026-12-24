#pragma once
// Uses the window from the command line, on a clock of its own, so a movement can be stopped at any moment and photographed.
#include <functional>
#include <string>

namespace script {
    // Runs steps with commas between them, and calls `frame` with the seconds gone by after each. The pointer is in the page's pixels.
    //   point 1700 187, press, release, wheel -1, key Shift+Home, type 12.5, wait 80
    //   rush 7 Tab 8 Enter    keys and letters with no time at all between them
    // Copying and pasting stay in the program, so the person's own clipboard is left alone.
    void run(const std::string& steps, float scale, const std::function<void(double)>& frame);
}
