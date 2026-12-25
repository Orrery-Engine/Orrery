// Letters and icons as Windows draws them. directwrite.cpp is the one file in the editor that may
// include Windows' headers, so there's no Windows type here. It has the name CI's rules know it by.
#pragma once

#include "core/error.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace orrery::ui::directwrite {

// A font at one weight and one exact size. The size needn't be whole, as 13 at 150% is 19.5.
struct Cut {
    std::string family;
    int weight = 400;
    float pixels = 0;
};


// An open cut.
struct Face;


// Opens a cut. notFound with path font when Windows hasn't got the family or can't open it.
Result<std::shared_ptr<Face>> open(const Cut& cut);


// How far the font reaches above and below the line its letters stand on, each in whole pixels.
struct Height {
    float up = 0, down = 0;
};

Height height(const Face& face);


// One letter, drawn. The box is empty for a space.
struct Letter {
    // The box's top left corner, from where the letter starts on the line it stands on. A top above
    // that line is below 0.
    int left = 0, top = 0;
    int width = 0, height = 0;

    // How far the next letter is, before any kerning.
    float advance = 0;

    // How much of each pixel the letter covers, from 0 to 255, row by row from the top.
    std::vector<uint8_t> cover;
};


// Whether the font has the letter.
bool has(const Face& face, uint32_t letter);


// Draws a letter, starting this far right of a whole pixel. Nothing when the font hasn't got it.
std::optional<Letter> draw(const Face& face, uint32_t letter, float shift);


// How far each letter of some UTF-8 moves the next one along, kerned and with figures of one width.
// There's one for each code point, and one that joins the letter before it moves nothing along.
std::vector<float> advances(const Face& face, std::string_view words);


// Draws the inside of an SVG that is 256 across and 256 down into a square of this many pixels.
// Gives back how much of each pixel it covers, from 0 to 255, row by row from the top.
std::vector<uint8_t> icon(std::string_view markup, int pixels);

} // namespace orrery::ui::directwrite
