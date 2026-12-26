// Scripts of input, which is how the editor is used with no hand on it. Reading one turns its text
// into what a window would have heard, and playing it passes that on, on a clock of its own.
//
// A script is steps with a comma or a new line between them. A line that starts with # is a comment,
// commas and all. A # further along a line is part of its step, so "type #1" types it.
//
//   point 1700 187            moves the pointer there, in pixels at 100%
//   press, release            the left button, or with middle or right after it
//   wheel -1                  notches
//   hold Alt, let Alt         keeps a key down across other steps
//   key Shift+Home            a key, after any of Ctrl+, Shift+ and Alt+
//   type 12.5                 text, as far as the end of the step
//   rush 7 Tab 8 Enter        keys and text with no time between them
//   wait 80                   milliseconds of the script's own time
//   drop models/box.glb       a file dropped where the pointer is, from the script's own folder
//
// Keys go by the names window::Input gives them, such as K, Escape, Left and Left Shift. Enter,
// Esc, Ctrl, Shift and Alt are read as well. A word of rush is typed when it's one character or a
// number, and pressed as a key otherwise. A dropped file has to be there.
//
// A script is saved as UTF-8.
//
// A comma always ends a step, inside type too. So "type 1,5" is two steps, and is refused as there's
// no step called 5. A script can't type a comma.
#pragma once

#include "core/error.h"
#include "window/window.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace orrery::ui::script {

// One step, as what it does: what a window would have heard all at once, or time going by.
struct Step {
    std::vector<window::Input> inputs;
    double wait = 0; // seconds
};


// The steps of a script, for a window at this scale whose dropped files are found from this folder.
// invalid for the first step that can't be read. Its path is the line, such as "line 3", its got is
// the step, and its detail is a sentence that has both.
Result<std::vector<Step>> read(std::string_view text, float scale, const std::filesystem::path& folder);


// Plays the steps into the open Drawing. hear is given each input, and has to tell Dear ImGui of it.
// frame draws one, so many seconds of the script's time after the last, and gives back how many
// seconds later it wants another, or none when it doesn't. From here on copying and pasting stay in
// the program. Stops at frame's first error.
Result<Ok> play(std::span<const Step> steps, const std::function<void(const window::Input&)>& hear,
                const std::function<Result<std::optional<double>>(double seconds)>& frame);

} // namespace orrery::ui::script
