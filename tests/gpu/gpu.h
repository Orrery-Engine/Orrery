// What a test that needs a graphics card asks: whether there is one, and whether anything was said.
#pragma once

#include "render/direct3d.h"

#include <doctest/doctest.h>


// Which of these cards open takes, when each already says whether it traces rays.
inline std::optional<size_t> chosen(std::span<const orrery::render::Gpu> cards, bool software) {
    auto known = [&](size_t index) { return cards[index].traces; };
    return orrery::render::direct3d::choose(cards, software, known);
}


// Whether a renderer can open here. Asked once, as doctest calls it for every test before main.
inline bool gpu() {
    using namespace orrery::render;
    static const bool here = chosen(gpus(), false).has_value();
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
