// What is drawn over a finished picture.

#pragma once

#include "core/id.h"
#include "core/maths.h"

#include <vector>

namespace orrery {

// A colour for drawing over a picture, and for nothing else. A component's stored colour is three
// doubles, described with colour() in describe.h.
struct Colour {
    float red = 1, green = 1, blue = 1, alpha = 1;
};

// The lines and outlines to draw on top of one picture.
struct Overlay {
    // A line between two points in the world.
    struct Stroke {
        Vec3 from, to;
        Colour colour;
        double width = 1.5;  // in pixels
        bool through = true; // still shows, fainter, where something stands in front of it
    };

    // A line round an object and everything under it.
    struct Outline {
        Id object;
        Colour colour;
    };

    std::vector<Stroke> strokes;
    std::vector<Outline> outlines;
};

} // namespace orrery
