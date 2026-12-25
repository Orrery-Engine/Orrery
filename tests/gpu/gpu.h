// What a test that needs a graphics card asks: whether there is one, and whether anything was said.
#pragma once

#include "render/direct3d.h"

#include <doctest/doctest.h>


// Whether a renderer can open here. Asked once, as doctest calls it for every test before main.
inline bool gpu() {
    using namespace orrery::render;
    static const bool here = direct3d::choose(gpus(), false).has_value();
    return here;
}


// Whether the debug layer was asked for. Without it nothing is heard of what a close left alive.
inline bool listening() { return orrery::render::direct3d::listening(); }


// Fails the test holding it if Direct3D's debug layer or NVRHI's validation said anything. Declare
// it ahead of every renderer, so that they're closed by the time it looks.
struct Quiet {
    ~Quiet() {
        for (const auto& message : orrery::render::direct3d::said()) {
            FAIL_CHECK(message);
        }
    }
};
