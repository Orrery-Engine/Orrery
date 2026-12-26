#pragma once

#include "describe/describe.h"

namespace orrery {

// A value equal to the default set here is left out of the object's file. Changing a default changes
// every saved object that never set that value, and no file shows that it did.

struct Transform {
    double position[3]{0, 0, 0};
    double rotation[4]{0, 0, 0, 1};
    double scale[3]{1, 1, 1};
};

struct Light {
    int kind = 0; // point, spot, sun
    double colour[3]{1, 1, 1};
    double lumens = 800;
    double cone = 45;   // a spot's whole angle
    double lux = 10000; // a sun's brightness. lumens is for a point and a spot
};

struct Camera {
    double angle = 60; // the height of the view
    double nearest = 0.1;
    double farthest = 1000;
    double exposure = 5; // EV100, where 5 is a room at night
};

struct Mesh {
    Id model;
};

// Registers camera, light, mesh and transform.
void builtin(Schema& schema);

} // namespace orrery
