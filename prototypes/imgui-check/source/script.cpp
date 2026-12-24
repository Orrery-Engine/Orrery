#include "script.h"
#include <algorithm>
#include <imgui.h>
#include <sstream>
#include <stdexcept>

// How long a key or a press takes, in seconds. Next to nothing, so `wait` alone says how far a movement has got.
static constexpr double touch = 0.0001;

static ImGuiKey find(const std::string& name) {
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; key++) if (name == ImGui::GetKeyName(ImGuiKey(key))) return ImGuiKey(key);
    throw std::runtime_error("There's no key called " + name + ".");
}

static void tap(std::string name, const std::function<void(double)>& frame) {
    auto& io = ImGui::GetIO();
    std::vector<ImGuiKey> keys;
    for (auto [word, key] : {std::pair{"Ctrl+", ImGuiMod_Ctrl}, {"Shift+", ImGuiMod_Shift}}) {
        if (!name.starts_with(word)) continue;
        keys.push_back(ImGuiKey(key));
        name.erase(0, std::strlen(word));
    }
    keys.push_back(find(name));
    for (auto each : keys) io.AddKeyEvent(each, true);
    frame(touch);
    for (auto each : keys) io.AddKeyEvent(each, false);
    frame(touch);
}

void script::run(const std::string& steps, float scale, const std::function<void(double)>& frame) {
    auto& io = ImGui::GetIO();
    static std::string copied;
    ImGui::GetPlatformIO().Platform_SetClipboardTextFn = [](ImGuiContext*, const char* words) { copied = words; };
    ImGui::GetPlatformIO().Platform_GetClipboardTextFn = [](ImGuiContext*) { return copied.c_str(); };

    frame(touch);
    std::istringstream list(steps);
    for (std::string step; std::getline(list, step, ',');) {
        std::istringstream words(step);
        std::string verb, rest;
        words >> verb >> std::ws;
        std::getline(words, rest);
        std::istringstream numbers(rest);
        float one = 0, other = 0;
        numbers >> one >> other;
        if (verb == "wait") {
            // At sixty frames a second, as a screen would.
            for (double left = one / 1000; left > 0; left -= 1 / 60.0) frame(std::min(left, 1 / 60.0));
            continue;
        }
        if (verb == "key") {
            tap(rest, frame);
            continue;
        }
        if (verb == "rush") {
            std::istringstream keys(rest);
            for (std::string each; keys >> each;) {
                if (each.size() < 3) {
                    io.AddInputCharactersUTF8(each.c_str());
                    continue;
                }
                io.AddKeyEvent(find(each), true);
                io.AddKeyEvent(find(each), false);
            }
            // Dear ImGui spreads what came at once over as many frames as it needs.
            for (int index = 0; index < 40; index++) frame(touch);
            continue;
        }
        if (verb == "point") io.AddMousePosEvent(one * scale, other * scale);
        else if (verb == "press" || verb == "release") io.AddMouseButtonEvent(0, verb == "press");
        else if (verb == "wheel") io.AddMouseWheelEvent(0, one);
        else if (verb == "type") io.AddInputCharactersUTF8(rest.c_str());
        else throw std::runtime_error("I don't understand the step " + step + ".");
        frame(touch);
    }
    // What a key set off can need two frames more to show.
    frame(touch);
    frame(touch);
}
