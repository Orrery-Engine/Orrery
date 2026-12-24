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
    // Blurs again at the next draw, as if what's behind had changed.
    void forget();
    // Everything put in the pen's list before this shows through, and nothing after it does. `most` is the largest the box gets, in the
    // page's pixels, so that a box that grows can keep its textures. `shown` runs from 0 to 1.
    void draw(const Pen& pen, const Box& box, ImVec2 most, float radius, float shown, const Glass& glass);
}
