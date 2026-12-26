// What has been heard and not yet answered. Moving the caret takes Dear ImGui a few frames, and it
// drops whatever is typed meanwhile, so nothing goes in until the caret is where it's going.
#pragma once

namespace orrery::ui::queue {

// Starts Dear ImGui's frame, in place of ImGui::NewFrame, with as much of what's waiting as that
// frame can answer. The rest goes on waiting, in its order.
void begin();


// Whether some of it is waiting for a frame, and a loop has to go on drawing until none is. Keys
// that are held back until a button is let go don't count, or a window would draw for as long as
// somebody held it.
bool waiting();

} // namespace orrery::ui::queue
