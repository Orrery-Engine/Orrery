// The one Dear ImGui with no card that this program's cases press keys and buttons in.
#pragma once

#include "ui/look.h"
#include "ui/text.h"

#include <doctest/doctest.h>
#include <imgui.h>


// Makes it the one in use, with the fonts open. It's never let go: text keeps its fonts for good
// and can't open them in a second.
inline ImGuiContext* bench() {
    static ImGuiContext* context = nullptr;
    bool opened = context != nullptr;
    if (!opened) {
        context = ImGui::CreateContext();
    }
    ImGui::SetCurrentContext(context);

    if (!opened) {
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        REQUIRE(orrery::ui::text::load(1, orrery::ui::look::dark.strong).ok());
    }

    return context;
}
