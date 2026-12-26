// The lamp the sample's inspector shows. The sheet holds it, where the editor will have the world.
#pragma once

#include "ui/colour.h"

#include <array>
#include <string>
#include <vector>

namespace orrery::ui::sample {

// Who set the lumens, when, and what they were before.
struct Credit {
    std::string maker, time;
    double was = 0;
};


struct Lamp {
    std::string name = "Lamp";
    std::array<double, 3> position{-0.42, 0.98, 1.22}; // metres
    std::array<double, 3> rotation{};                  // degrees
    double scale = 1;
    int kind = 0; // Point, Spot or Sun
    Colour colour{1, 184 / 255.0, 102 / 255.0};
    double lumens = 450;
    bool shadows = true;
    std::vector<std::string> added; // the components somebody has added, such as "mesh"

    // The last to set the lumens, and the one before, who's shown again when a drag comes back to
    // where it began.
    Credit credit{"Otis", "14:32:07", 300};
    Credit before = credit;

    // How many things there are to undo. A whole drag is one.
    int steps = 0;
};

} // namespace orrery::ui::sample
