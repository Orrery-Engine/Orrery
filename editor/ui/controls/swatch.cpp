// A patch of a colour that's pressed to change it.
#include "ui/controls/swatch.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/shadow.h"

namespace orrery::ui {

// How much larger it is under the pointer.
constexpr float grown = 1.06f;


ImU32 swatch::paint(const Colour& colour) {
    auto [red, green, blue] = colour;

    return ImGui::ColorConvertFloat4ToU32({float(red), float(green), float(blue), 1});
}


bool swatch::draw(const Pen& pen, const char* name, const Box& box, const Colour& colour, bool open) {
    ImGui::PushID(name);

    bool pressed = control::press(pen, "patch", box);
    float wanted = ImGui::IsItemHovered() ? grown : 1;
    float size = motion::ease(ImGui::GetID("size"), wanted, look::fade, motion::quick);

    // It grows from its middle, by less than a pixel a side, so its edges go between pixels.
    Pen loose = pen;
    loose.loose = size != 1;
    Box patch = box.inset(box.w * (1 - size) / 2);
    float radius = look::round * size;

    loose.fill(patch, radius, paint(colour));
    const Shadow edge[] = {{0, 0, 1, pen.look.ring, true}};
    shadow::draw(loose, patch, radius, edge);

    if (open) {
        control::ring(loose, patch);
    }

    ImGui::PopID();
    return pressed;
}

} // namespace orrery::ui
