// Turning a model's encoded pictures into decoded ones that fit.
#pragma once

#include "core/error.h"
#include "core/picture.h"

#include <cstdint>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace orrery::pictures {

// The most pixels a side of a model's picture. A bigger one is halved until it fits.
constexpr int pictureLimit = 4096;


// One picture as it lies in a model's files. The name is what a refusal calls it.
struct File {
    std::span<const uint8_t> bytes;
    std::string name;
};


// The pictures in the order given, none with a side over pictureLimit. Pictures that come to more
// than allowed between them are range, before any is decoded. Otherwise the refusal is that of the
// first picture in the list that has one, and busy once stop is asked. Throws std::bad_alloc when
// there isn't memory enough.
Result<std::vector<Picture>> decode(std::span<const File> files,
                                    uint64_t allowed, // bytes
                                    std::stop_token stop);

} // namespace orrery::pictures
