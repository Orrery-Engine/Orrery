// The renderer's face. What it asks of Windows is in direct3d.cpp.
#include "render/renderer.h"

#include "core/platform.h"
#include "render/direct3d.h"
#include "render/shader.h"

#include <nvrhi/nvrhi.h>

#include <cstring>
#include <format>
#include <utility>

namespace orrery::render {

// What shows where nothing is drawn, which is 13, 13, 15 in a picture's bytes.
const nvrhi::Color background(13 / 255.0f, 13 / 255.0f, 15 / 255.0f, 1);

// The format of a capture's target and of every pipeline that draws into it, which have to match.
// It isn't an sRGB one, so that no curve touches the bytes.
constexpr nvrhi::Format format = nvrhi::Format::RGBA8_UNORM;

// The fewest and the most pixels a side of a capture has.
constexpr int smallestSide = 16;
constexpr int largestSide = 8192;


// What a pipeline is made from: a shader file and its two entry points.
struct Listed {
    const char* file;
    const char* vertex;
    const char* pixel;
};

// Every pipeline the renderer draws with. All are made when it opens, so that no frame waits.
constexpr Listed listed[] = {{"triangle.slang", "vertex", "pixel"}};


struct Renderer::Inside {
    direct3d::Device device;
    Shaders shaders;
    // In the list's order. They're declared after the device, so that they're let go before it.
    std::vector<nvrhi::GraphicsPipelineHandle> pipelines;
};


// What's said when the card gives back nothing for a shader, as a lost card does.
static Error unusable(const char* file) {
    auto advice = std::format("The graphics card couldn't use the shader {}. Restart the program, "
                              "or update its driver.",
                              file);
    return {"notFound", "gpu", advice, "", ""};
}


// One entry point of a file, compiled or taken from the cache, as a shader on the card.
static Result<nvrhi::ShaderHandle> load(nvrhi::IDevice& device, Shaders& shaders, const char* file,
                                        const char* entry, nvrhi::ShaderType type) {
    auto code = shaders.find(file, entry);
    if (!code.ok()) {
        return code.error();
    }

    auto description = nvrhi::ShaderDesc().setShaderType(type).setDebugName(file);
    auto shader = device.createShader(description, code.value().data(), code.value().size());
    if (!shader) {
        return unusable(file);
    }

    return shader;
}


// Makes every pipeline on the list, in its order. This stays on one thread, as NVRHI keeps the root
// signatures that pipelines share in a cache with no lock.
static Result<std::vector<nvrhi::GraphicsPipelineHandle>> make(nvrhi::IDevice& device,
                                                               Shaders& shaders) {
    // A triangle hides nothing yet, and there's no depth buffer to test against.
    nvrhi::RenderState state;
    state.depthStencilState.disableDepthTest();

    auto target = nvrhi::FramebufferInfo().addColorFormat(format);
    std::vector<nvrhi::GraphicsPipelineHandle> pipelines;

    for (const auto& each : listed) {
        auto vertex = load(device, shaders, each.file, each.vertex, nvrhi::ShaderType::Vertex);
        if (!vertex.ok()) {
            return vertex.error();
        }

        auto pixel = load(device, shaders, each.file, each.pixel, nvrhi::ShaderType::Pixel);
        if (!pixel.ok()) {
            return pixel.error();
        }

        auto description = nvrhi::GraphicsPipelineDesc()
                               .setVertexShader(vertex.value())
                               .setPixelShader(pixel.value())
                               .setRenderState(state);
        auto pipeline = device.createGraphicsPipeline(description, target);
        if (!pipeline) {
            return unusable(each.file);
        }

        pipelines.push_back(std::move(pipeline));
    }

    return pipelines;
}


// Opens a renderer on the card direct3d chooses, with every pipeline made.
Result<std::unique_ptr<Renderer>> Renderer::open(Cache& cache, bool software) {
    auto device = direct3d::open(software);
    if (!device.ok()) {
        return device.error();
    }

    auto folder = direct3d::shaders();
    auto inside = std::make_unique<Inside>(std::move(device.value()), Shaders(folder, cache));

    auto pipelines = make(*inside->device.nvrhi, inside->shaders);
    if (!pipelines.ok()) {
        auto error = pipelines.error();
        // A shader's name alone doesn't tell a person where to put it.
        if (error.code == "notFound" && error.path != "gpu") {
            error.detail += " Looked in " + platform::spell(folder) + ".";
        }

        return error;
    }

    inside->pipelines = std::move(pipelines.value());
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


// Draws a picture of the size asked for and reads it back from the card. It uses only what open
// made, so that nothing is compiled while a frame is drawn.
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

    // A texture is cleared fastest, and without a warning, to the colour it was made with.
    auto description = nvrhi::TextureDesc()
                           .setWidth(width)
                           .setHeight(height)
                           .setFormat(format)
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

    auto attached = nvrhi::FramebufferDesc().addColorAttachment(target);
    auto framebuffer = device.createFramebuffer(attached);
    if (!framebuffer) {
        return failed;
    }

    auto commands = device.createCommandList();
    commands->open();
    commands->clearTextureFloat(target, nvrhi::AllSubresources, background);

    // The viewport and the scissor are no part of a pipeline, so every draw sets them.
    auto whole = framebuffer->getFramebufferInfo().getViewport();
    auto drawing = nvrhi::GraphicsState()
                       .setPipeline(inside->pipelines.front())
                       .setFramebuffer(framebuffer)
                       .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(whole));
    // The triangle, first on the list. Its shader places the three corners itself.
    commands->setGraphicsState(drawing);
    commands->draw(nvrhi::DrawArguments().setVertexCount(3));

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
