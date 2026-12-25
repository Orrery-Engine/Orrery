// What a window heard, passed on to Dear ImGui.
#pragma once

#include "window/window.h"

#include <imgui.h>

#include <string_view>

namespace orrery::ui::input {

// Dear ImGui's key for a name as window::Input spells it, or ImGuiKey_None when it has none.
ImGuiKey key(std::string_view name);


// Tells Dear ImGui about an input, for its next frame. What isn't about keys or the pointer, such
// as a new size or a dropped file, is for the program and does nothing here.
void hear(const window::Input& input);


// Whether some of it is still waiting. Dear ImGui spreads quick inputs over several frames, so a
// loop has to go on drawing until none are left.
bool waiting();


// The shape Dear ImGui wants the mouse's pointer to have, after a frame.
window::Pointer pointer();

} // namespace orrery::ui::input
