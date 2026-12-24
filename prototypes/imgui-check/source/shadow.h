#pragma once
// CSS box-shadow, in all the ways the look uses it: a soft shadow under something, a line round it, and light on an inner edge.
#include "shader.h"
#include <span>

struct Shadow {
    float down, blur, spread;
    ImU32 colour;
    bool inside = false;
};

namespace shadow {
    void load(ID3D11Device* device);
    // Nothing is drawn under the box itself for an outer shadow, since the box may be see-through.
    void draw(const Pen& pen, const Box& box, float radius, std::span<const Shadow> shadows);
}
