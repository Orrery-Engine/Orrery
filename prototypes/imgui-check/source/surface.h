#pragma once
// A panel's face and the line round it, with the view's light along the edge that faces the view, as `.surface` in look.css.
#include "shader.h"

namespace surface {
    void load(ID3D11Device* device);
    // For a panel with the view at its left.
    void draw(const Pen& pen, const Box& box);
}
