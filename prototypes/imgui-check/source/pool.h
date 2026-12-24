#pragma once
// A light's portrait: a pool of its own colour on the dark, as strong as the light is.
#include "shader.h"

namespace pool {
    void load(ID3D11Device* device);
    // `colour` is the light's, and `power` is how strong it looks from 0 to 1.
    void draw(const Pen& pen, const Box& box, float radius, ImU32 colour, float power);
}
