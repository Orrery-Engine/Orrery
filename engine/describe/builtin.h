#pragma once

#include "describe/describe.h"

namespace orrery {

struct Transform {
    double position[3]{0, 0, 0};
    double rotation[4]{0, 0, 0, 1};
    double scale[3]{1, 1, 1};
};

struct Light {
    int kind = 0; // point, spot, sun
    double colour[3]{1, 1, 1};
    double lumens = 800;
};

// Registers transform and light.
void builtin(Schema& schema);

} // namespace orrery
