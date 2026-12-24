#pragma once
// Frosted glass. What's already drawn behind a box comes through it blurred, richer and brighter, under the glass's own tint.
#include "shader.h"

struct Glass {
    // As CSS gives it: the standard deviation, in the page's pixels.
    float blur;
    float rich, glow;
    ImU32 tint;
};

namespace glass {
    void load(ID3D11Device* device);
    // Everything put in the pen's list before this shows through, and nothing after it does.
    void draw(const Pen& pen, const Box& box, float radius, const Glass& glass);
}
