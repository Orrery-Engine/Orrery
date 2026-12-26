// Pressing, fading and keeping a number in its range, for every control.
#include "ui/controls/control.h"

#include "ui/look.h"
#include "ui/shadow.h"
#include "ui/typing.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>

namespace orrery::ui {

// Two decimals, which is what a drag lands on.
constexpr double hundredths = 100;

// How thick the line round a field is, and how far inside the field it starts, in the page's
// pixels.
constexpr float outline = 2;
constexpr float within = 1;


double Measure::inside(double number) const {
    double rounded = std::round(number * hundredths) / hundredths;

    return std::clamp(rounded, least, most);
}


std::optional<Change> Grip::give(double value) {
    if (value == last) {
        return std::nullopt;
    }

    Change change{value, !given};
    last = value;
    given = true;
    return change;
}


ImU32 control::mix(ImU32 from, ImU32 to, float part) {
    ImVec4 one = ImGui::ColorConvertU32ToFloat4(from);
    ImVec4 other = ImGui::ColorConvertU32ToFloat4(to);
    float alpha = one.w + (other.w - one.w) * part;
    if (alpha <= 0) {
        return 0;
    }

    // Each colour counts for as much as it shows. A see-through white on its way to blue would
    // otherwise pass through a paler blue than the page's.
    float before = one.w * (1 - part) / alpha;
    float after = other.w * part / alpha;

    return ImGui::ColorConvertFloat4ToU32({
        one.x * before + other.x * after,
        one.y * before + other.y * after,
        one.z * before + other.z * after,
        alpha,
    });
}


bool control::press(const Pen& pen, const char* name, const Box& box) {
    ImVec2 low = pen.low(box);
    ImVec2 high = pen.high(box);

    ImGui::SetCursorScreenPos(low);
    // Dear ImGui is told that it counts for the keyboard, so that Tab goes on from the last one
    // pressed. Tab doesn't stop at one, as nothing can be typed in it.
    bool pressed = ImGui::InvisibleButton(name, {high.x - low.x, high.y - low.y}, ImGuiButtonFlags_EnableNav);
    if (ImGui::IsItemActive()) {
        typing::hold();
    }

    return pressed;
}


bool control::dropped() {
    if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        return false;
    }

    ImGui::ClearActiveID();
    return true;
}


bool control::pointed(const Pen& pen, const Box& box) {
    // Dear ImGui's own list of what it has been told is switched off, which it only tells of an
    // item.
    bool off = (ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;

    return !off && ImGui::IsMouseHoveringRect(pen.low(box), pen.high(box));
}


void control::field(const Pen& pen, const Box& box) { pen.fill(box, look::round, pen.look.fill); }


void control::ring(const Pen& pen, const Box& box) {
    // CSS's outline, which starts inside the field and has its corners follow.
    const Shadow line[] = {{0, 0, outline, pen.look.accentBright}};

    shadow::draw(pen, box.inset(within), look::round - within, line);
}

} // namespace orrery::ui
