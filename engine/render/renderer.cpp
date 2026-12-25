// The renderer's face. What it asks of Windows is in direct3d.cpp.
#include "render/renderer.h"

#include "render/direct3d.h"

#include <nvrhi/nvrhi.h>

#include <cstring>
#include <utility>

namespace orrery::render {

// What shows where nothing is drawn, which is 13, 13, 15 in a picture's bytes.
const nvrhi::Color background(13 / 255.0f, 13 / 255.0f, 15 / 255.0f, 1);

// The fewest and the most pixels a side of a capture has.
constexpr int smallestSide = 16;
constexpr int largestSide = 8192;


struct Renderer::Inside {
    direct3d::Device device;
};


// Opens a renderer on the card direct3d chooses.
Result<std::unique_ptr<Renderer>> Renderer::open(bool software) {
    auto device = direct3d::open(software);
    if (!device.ok()) {
        return device.error();
    }

    auto inside = std::make_unique<Inside>(std::move(device.value()));
    return std::unique_ptr<Renderer>(new Renderer(std::move(inside)));
}


Renderer::Renderer(std::unique_ptr<Inside> inside) : inside(std::move(inside)) {}


Renderer::~Renderer() = default;


// The card this renderer is open on.
const Gpu& Renderer::gpu() const { return inside->device.gpu; }


// Why a side of a capture can't be that long, or nothing when it can.
static std::optional<Error> refused(const char* side, int length) {
    if (length >= smallestSide && length <= largestSide) {
        return std::nullopt;
    }

    auto want = std::to_string(smallestSide) + " to " + std::to_string(largestSide);
    auto got = std::to_string(length);
    return Error{"range", side, "That side of a capture is too short or too long.", want, got};
}


// Clears a picture of the size asked for and reads it back from the card.
Result<Picture> Renderer::capture(int width, int height) {
    if (auto error = refused("width", width)) {
        return *error;
    }
    if (auto error = refused("height", height)) {
        return *error;
    }

    nvrhi::IDevice& device = *inside->device.nvrhi;
    Error failed{"notFound", "gpu",
                 "The graphics card couldn't make the picture. Restart the program, or update its "
                 "driver.",
                 "", ""};

    // Not an sRGB format, so that no curve touches the bytes. A texture is cleared fastest, and
    // without a warning, to the colour it was made with.
    auto description = nvrhi::TextureDesc()
                           .setWidth(width)
                           .setHeight(height)
                           .setFormat(nvrhi::Format::RGBA8_UNORM)
                           .setIsRenderTarget(true)
                           .setClearValue(background)
                           .enableAutomaticStateTracking(nvrhi::ResourceStates::RenderTarget)
                           .setDebugName("capture");

    auto read = nvrhi::CpuAccessMode::Read;
    auto target = device.createTexture(description);
    auto copy = device.createStagingTexture(description, read);
    // Before the command list, as NVRHI doesn't check what it makes for one on a lost card.
    if (!target || !copy) {
        return failed;
    }

    auto commands = device.createCommandList();
    commands->open();
    commands->clearTextureFloat(target, nvrhi::AllSubresources, background);
    commands->copyTexture(copy, nvrhi::TextureSlice(), target, nvrhi::TextureSlice());
    commands->close();
    device.executeCommandList(commands);

    // Waits for the card to finish the copy.
    size_t pitch = 0;
    void* mapped = device.mapStagingTexture(copy, nvrhi::TextureSlice(), read, &pitch);
    if (!mapped) {
        return failed;
    }

    Picture picture{width, height};
    size_t row = size_t(width) * 4;
    picture.pixels.resize(row * height);

    // The card pads each row out, so they're copied one at a time.
    auto from = static_cast<const uint8_t*>(mapped);
    for (int line = 0; line < height; line++) {
        std::memcpy(&picture.pixels[line * row], from + line * pitch, row);
    }

    device.unmapStagingTexture(copy);
    // Lets go of what the finished command list was holding.
    device.runGarbageCollection();

    return picture;
}

} // namespace orrery::render
