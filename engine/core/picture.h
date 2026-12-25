// A picture held in memory, and the one agreed measure of how far apart two pictures are.
#pragma once

#include "core/error.h"

#include <cstdint>
#include <span>
#include <vector>

namespace orrery {

// A pixel differs loudly when its difference is over this, in steps of a colour channel from
// 0 to 255.
constexpr int loudness = 8;

// The most pixels a side of a picture that's read or written.
constexpr int sideLimit = 16384;


struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> pixels; // RGBA, sRGB, rows from the top
};


// A pixel's difference is the largest of its red, green and blue differences. Alpha isn't compared.
struct Difference {
    double mean = 0;  // over all pixels, from 0 to 255
    int worst = 0;    // the largest, from 0 to 255
    double share = 0; // the part of the pixels that differ loudly, from 0 to 1
};


enum class Format { png, jpeg };

// Which of the two the bytes begin as, from their first few alone. invalid when it's neither.
Result<Format> format(std::span<const uint8_t> file);

// Whether the pixels are as many as the width and height say.
bool filled(const Picture& picture);

// Ok when the bytes hold a PNG or a JPEG right to its end, and the checksums match on the chunks a
// PNG's picture is made from. Windows reads a cut or damaged one and reports success. Otherwise
// invalid, saying which of the two.
Result<Ok> whole(std::span<const uint8_t> file);

// How far apart two pictures are. mismatch when their sizes differ.
Result<Difference> differ(const Picture& one, const Picture& other);

// For each pixel, whether the two differ loudly there. Throws std::invalid_argument where
// differ refuses.
std::vector<bool> loud(const Picture& one, const Picture& other);

// The first picture in grey, with red where the two differ loudly. Throws as loud does.
Picture marked(const Picture& one, const Picture& other);

} // namespace orrery
