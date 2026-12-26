// A switch that's on or off.
#include "ui/controls/toggle.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/shadow.h"

namespace orrery::ui {

// The space between the knob and the switch's edge.
constexpr float gap = 2;


Box toggle::knob(const Box& box, float along) {
    float size = box.h - 2 * gap;

    return {box.x + gap + along * (box.w - 2 * gap - size), box.y + gap, size, size};
}


std::optional<bool> toggle::draw(const Pen& pen, const char* name, float x, float y, bool on) {
    ImGui::PushID(name);
    Box box{x, y, width, height};

    bool pressed = control::press(pen, "switch", box);

    // The page fades the colour on one curve and slides the knob on the other.
    float filled = motion::ease(ImGui::GetID("filled"), on, look::slide);
    float along = motion::ease(ImGui::GetID("along"), on, look::slide, motion::quick);
    pen.fill(box, height / 2, control::mix(pen.look.track, pen.look.accent, filled));

    Box round = knob(box, along);
    shadow::draw(pen, round, round.h / 2, look::switchShadow);
    pen.fill(round, round.h / 2, look::knob);

    ImGui::PopID();
    return pressed ? std::optional(!on) : std::nullopt;
}

} // namespace orrery::ui
