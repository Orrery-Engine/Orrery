// Draws a world. So far it draws one triangle.
#pragma once

#include "asset/cache.h"
#include "core/error.h"
#include "core/picture.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace orrery::render {

// A graphics card as Windows lists it. memory is the video memory of its own, in bytes.
struct Gpu {
    std::string name;
    uint64_t memory = 0;
    bool traces = false, software = false;
};


// Every card here, the software one included.
std::vector<Gpu> gpus();


class Renderer {
public:
    // Opens the card with the most memory that traces rays. With software set, or
    // ORRERY_SOFTWARE=1, Windows' software renderer counts too. notFound with path gpu when none
    // will do or it can't use a shader, and with path debug when ORRERY_GRAPHICS_DEBUG=1 and
    // there's no debug layer.
    //
    // Every pipeline is made here, from the shaders in the folder ORRERY_SHADERS names, or else in
    // shaders beside the program. A shader that's missing or doesn't compile gives Shaders::find's
    // error. What's compiled is kept in the cache, which has to outlive the renderer.
    static Result<std::unique_ptr<Renderer>> open(Cache& cache, bool software = false);
    ~Renderer();

    const Gpu& gpu() const;

    // A picture of one red triangle. range for a side under 16 or over 8,192, and notFound with
    // path gpu when the card can't make it.
    Result<Picture> capture(int width, int height);

    // Makes again the pipelines whose shaders have changed on disk, and gives back whether any had.
    // One that fails keeps drawing as it was and its error comes back, and it isn't tried again
    // until its file changes. It compiles, so call it between frames, on the thread that draws.
    Result<bool> reload();

private:
    // NVRHI's types stay out of this header.
    struct Inside;

    explicit Renderer(std::unique_ptr<Inside> inside);

    std::unique_ptr<Inside> inside;
};

} // namespace orrery::render
