// Draws a world. So far it finds a graphics card and opens it.
#pragma once

#include "core/error.h"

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
    // will do, and with path debug when ORRERY_GRAPHICS_DEBUG=1 and there's no debug layer.
    static Result<std::unique_ptr<Renderer>> open(bool software = false);
    ~Renderer();

    const Gpu& gpu() const;

private:
    // NVRHI's types stay out of this header.
    struct Inside;

    explicit Renderer(std::unique_ptr<Inside> inside);

    std::unique_ptr<Inside> inside;
};

} // namespace orrery::render
