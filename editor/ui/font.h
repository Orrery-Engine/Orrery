// DirectWrite's letters as fonts of Dear ImGui's, coloured as strongly as Chrome colours them.
#pragma once

#include "ui/directwrite.h"

#include <imgui.h>

#include <array>
#include <cstdint>
#include <memory>

namespace orrery::ui::font {

// How much of a pixel to colour, for how much of it a letter covers. Both go from 0 to 255.
using Weights = std::array<uint8_t, 256>;


// The weights for letters this bright, from 0 for black to 1 for white.
Weights weigh(float light);


// Adds a font to the atlas, for letters this bright that start this far right of a whole pixel. It
// goes when the atlas removes it. A letter is drawn once for every font it's used in.
ImFont* add(ImFontAtlas& atlas, std::shared_ptr<directwrite::Face> face,
            float size, // in whole pixels, as Dear ImGui rounds it
            float light, float shift);

} // namespace orrery::ui::font
