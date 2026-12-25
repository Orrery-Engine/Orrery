// A model in memory, and the run of bytes it's baked into so that it loads fast.
#pragma once

#include "core/error.h"
#include "core/maths.h"
#include "core/picture.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace orrery {

// Goes up whenever the packed layout changes, so that bytes in an older layout are refused.
constexpr uint32_t modelVersion = 1;


struct Vertex {
    float position[3], normal[3], tangent[4], uv[2];
};

// Which of the model's pictures a surface uses for each thing, or -1 for none.
struct Maps {
    int colour = -1, normal = -1, rough = -1, glow = -1;
};

struct Surface {
    float colour[4]{1, 1, 1, 1}, glow[3]{0, 0, 0};
    float metal = 0, rough = 1;
    Maps maps;
    bool cutout = false;
};

// A run of indices drawn with one surface.
struct Part {
    uint32_t first = 0, count = 0;
    int surface = 0;
};

struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Part> parts;
    std::vector<Surface> surfaces;
    std::vector<Picture> pictures;
    std::vector<std::string> skipped; // what its file has and this leaves out, like "2 skins"
    Box box;
};


// The model as bytes. It writes what it's given: unpack is what refuses a model that points at
// things it hasn't got.
std::vector<uint8_t> pack(const Model& model);

// The model the bytes hold. invalid when they aren't a whole model of today's version.
Result<Model> unpack(std::span<const uint8_t> bytes);

} // namespace orrery
