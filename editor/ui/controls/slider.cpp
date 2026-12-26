// A number as a place along a track, for one that has a least and a most.
#include "ui/controls/slider.h"

#include "ui/look.h"
#include "ui/motion.h"
#include "ui/shadow.h"

#include <algorithm>
#include <cmath>

namespace orrery::ui {

// How thick the track is, and how wide the knob is at rest.
constexpr float track = 4;
constexpr float resting = 16;

// How much larger the knob is while it's held.
constexpr float grown = 1.12f;

// The slider in hand. There's one pointer, so there's never a second.
static Grip grip;


float slider::share(double value, const Measure& measure) {
    double range = measure.most - measure.least;

    return float((value - measure.least) / range);
}


double slider::value(float share, const Measure& measure) {
    double range = measure.most - measure.least;
    double exact = measure.least + double(std::clamp(share, 0.0f, 1.0f)) * range;

    return measure.inside(std::round(exact / measure.step) * measure.step);
}


Box slider::knob(const Box& box, float share, float size) {
    return {box.x + box.w * share - size / 2, box.y + (box.h - size) / 2, size, size};
}


std::optional<Change> slider::draw(const Pen& pen, const char* name, const Box& box, double value, const Measure& measure) {
    ImGui::PushID(name);
    std::optional<Change> change;

    control::press(pen, "hold", box);
    bool held = ImGui::IsItemActive();

    if (held || ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (ImGui::IsItemActivated()) {
        grip = {.from = value, .last = value};
    }
    if (held && control::dropped()) {
        held = false;
        change = grip.give(grip.from);
    } else if (held) {
        float across = ImGui::GetIO().MousePos.x / pen.scale - box.x;
        change = grip.give(slider::value(across / box.w, measure));
    }

    float place = share(value, measure);
    float lasting = held ? 0 : look::slide;
    float along = motion::ease(ImGui::GetID("along"), place, lasting, motion::quick);

    float wanted = held ? resting * grown : resting;
    float size = motion::ease(ImGui::GetID("size"), wanted, look::fade, motion::quick);

    Box run{box.x, box.y + (box.h - track) / 2, box.w, track};
    pen.fill(run, track / 2, pen.look.track);
    run.w *= along;
    pen.fill(run, track / 2, pen.look.accent);

    // Its middle keeps to the pixels it has at rest while it grows, and its edges go between them.
    Box still = knob(box, along, resting);
    float left = pen.snap(still.x) / pen.scale + (resting - size) / 2;
    float top = pen.snap(still.y) / pen.scale + (resting - size) / 2;
    Box round{left, top, size, size};

    Pen loose = pen;
    loose.loose = size != resting;
    shadow::draw(loose, round, size / 2, look::knobShadow);
    loose.fill(round, size / 2, look::knob);

    ImGui::PopID();
    return change;
}

} // namespace orrery::ui
