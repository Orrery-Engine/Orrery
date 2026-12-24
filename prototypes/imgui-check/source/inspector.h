#pragma once
// The inspector for one lamp: this panel's own layout, made out of the pieces in controls.h.
#include "pen.h"
#include <optional>
#include <string>

// A maker's change on its way through the numbers between the old value and the new one.
struct Travel {
    float from, to;
    // In seconds, on the clock in motion.h.
    double start;
};

struct Lamp {
    const char* name = "Lamp";
    const char* id = "e_7f3k2m9q4d1x";
    float position[3] = {-0.42f, 0.98f, 1.22f};
    float rotation[3] = {};
    float scale = 1;
    int kind = 0;
    unsigned colour = 0xffb866;
    float lumens = 450;
    std::optional<Travel> travel;
    // Who set the lumens last, when, and what they were before.
    bool mine = false;
    std::string time = "14:32:07";
    float was = 300;
};

namespace inspector {
    constexpr float width = 360;
    // Draws from the top left corner down. The panel is as tall as what it holds.
    void draw(const Pen& pen, float x, float y, Lamp& lamp);
    // Otis sets the lumens.
    void arrive(Lamp& lamp, float lumens);
}
