// SDL's names for the keys on one side, as window passes them on, and Dear ImGui's on the other.
#include "ui/input.h"

#include <imgui_internal.h>

#include <algorithm>
#include <charconv>
#include <iterator>

namespace orrery::ui {

using window::Input;

struct Key {
    std::string_view name;
    ImGuiKey key;
};

// Every key but the letters, the figures and F1 to F24, which are worked out from their names.
constexpr Key keys[] = {
    {"Tab", ImGuiKey_Tab},
    {"Left", ImGuiKey_LeftArrow},
    {"Right", ImGuiKey_RightArrow},
    {"Up", ImGuiKey_UpArrow},
    {"Down", ImGuiKey_DownArrow},
    {"PageUp", ImGuiKey_PageUp},
    {"PageDown", ImGuiKey_PageDown},
    {"Home", ImGuiKey_Home},
    {"End", ImGuiKey_End},
    {"Insert", ImGuiKey_Insert},
    {"Delete", ImGuiKey_Delete},
    {"Backspace", ImGuiKey_Backspace},
    {"Space", ImGuiKey_Space},
    {"Return", ImGuiKey_Enter},
    {"Escape", ImGuiKey_Escape},
    {"Left Ctrl", ImGuiKey_LeftCtrl},
    {"Left Shift", ImGuiKey_LeftShift},
    {"Left Alt", ImGuiKey_LeftAlt},
    {"Left GUI", ImGuiKey_LeftSuper},
    {"Right Ctrl", ImGuiKey_RightCtrl},
    {"Right Shift", ImGuiKey_RightShift},
    {"Right Alt", ImGuiKey_RightAlt},
    {"Right GUI", ImGuiKey_RightSuper},
    {"Application", ImGuiKey_Menu},
    {"'", ImGuiKey_Apostrophe},
    {",", ImGuiKey_Comma},
    {"-", ImGuiKey_Minus},
    {".", ImGuiKey_Period},
    {"/", ImGuiKey_Slash},
    {";", ImGuiKey_Semicolon},
    {"=", ImGuiKey_Equal},
    {"[", ImGuiKey_LeftBracket},
    {"\\", ImGuiKey_Backslash},
    {"]", ImGuiKey_RightBracket},
    {"`", ImGuiKey_GraveAccent},
    {"CapsLock", ImGuiKey_CapsLock},
    {"ScrollLock", ImGuiKey_ScrollLock},
    {"Numlock", ImGuiKey_NumLock},
    {"PrintScreen", ImGuiKey_PrintScreen},
    {"Pause", ImGuiKey_Pause},
    {"Keypad 0", ImGuiKey_Keypad0},
    {"Keypad 1", ImGuiKey_Keypad1},
    {"Keypad 2", ImGuiKey_Keypad2},
    {"Keypad 3", ImGuiKey_Keypad3},
    {"Keypad 4", ImGuiKey_Keypad4},
    {"Keypad 5", ImGuiKey_Keypad5},
    {"Keypad 6", ImGuiKey_Keypad6},
    {"Keypad 7", ImGuiKey_Keypad7},
    {"Keypad 8", ImGuiKey_Keypad8},
    {"Keypad 9", ImGuiKey_Keypad9},
    {"Keypad .", ImGuiKey_KeypadDecimal},
    {"Keypad /", ImGuiKey_KeypadDivide},
    {"Keypad *", ImGuiKey_KeypadMultiply},
    {"Keypad -", ImGuiKey_KeypadSubtract},
    {"Keypad +", ImGuiKey_KeypadAdd},
    {"Keypad Enter", ImGuiKey_KeypadEnter},
    {"Keypad =", ImGuiKey_KeypadEqual},
};

// The last of the F keys that Dear ImGui has.
constexpr int lastFunction = 24;


ImGuiKey input::key(std::string_view name) {
    if (name.size() == 1 && name[0] >= 'A' && name[0] <= 'Z') {
        return ImGuiKey(ImGuiKey_A + (name[0] - 'A'));
    }
    if (name.size() == 1 && name[0] >= '0' && name[0] <= '9') {
        return ImGuiKey(ImGuiKey_0 + (name[0] - '0'));
    }

    if (name.size() > 1 && name[0] == 'F') {
        int number = 0;
        const char* end = name.data() + name.size();
        auto read = std::from_chars(name.data() + 1, end, number);
        if (read.ptr == end && number >= 1 && number <= lastFunction) {
            return ImGuiKey(ImGuiKey_F1 + (number - 1));
        }
    }

    auto found = std::ranges::find(keys, name, &Key::name);
    return found == std::end(keys) ? ImGuiKey_None : found->key;
}


// Dear ImGui's number for a mouse button. It puts the right one ahead of the middle one.
static int button(int number) {
    switch (number) {
    case 2:
        return ImGuiMouseButton_Middle;
    case 3:
        return ImGuiMouseButton_Right;
    default:
        return ImGuiMouseButton_Left;
    }
}


// Says which of Ctrl, Shift and Alt are held, ahead of what was pressed with them.
static void modify(ImGuiIO& io, const Input& input) {
    io.AddKeyEvent(ImGuiMod_Ctrl, input.ctrl);
    io.AddKeyEvent(ImGuiMod_Shift, input.shift);
    io.AddKeyEvent(ImGuiMod_Alt, input.alt);
}


void input::hear(const Input& input) {
    ImGuiIO& io = ImGui::GetIO();
    auto x = float(input.x);
    auto y = float(input.y);

    switch (input.kind) {
    case Input::Kind::key:
        modify(io, input);
        // Dear ImGui repeats a held key at its own rate, and takes no notice of Windows' repeats.
        if (auto named = key(input.name); named != ImGuiKey_None) {
            io.AddKeyEvent(named, input.down);
        }
        break;

    case Input::Kind::text:
        io.AddInputCharactersUTF8(input.name.c_str());
        break;

    case Input::Kind::pointer:
        io.AddMousePosEvent(x, y);
        break;

    case Input::Kind::button:
        modify(io, input);
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(button(input.button), input.down);
        break;

    case Input::Kind::wheel:
        modify(io, input);
        io.AddMousePosEvent(x, y);
        io.AddMouseWheelEvent(0, float(input.notches));
        break;

    case Input::Kind::front:
        io.AddFocusEvent(input.down);
        break;

    case Input::Kind::size:
    case Input::Kind::scale:
    case Input::Kind::drop:
    case Input::Kind::close:
        break;
    }
}


window::Pointer input::pointer() {
    // Nothing asks for any other shape yet.
    switch (ImGui::GetMouseCursor()) {
    case ImGuiMouseCursor_ResizeEW:
        return window::Pointer::across;
    case ImGuiMouseCursor_TextInput:
        return window::Pointer::text;
    default:
        return window::Pointer::arrow;
    }
}


bool input::waiting() { return !ImGui::GetCurrentContext()->InputEventsQueue.empty(); }

} // namespace orrery::ui
