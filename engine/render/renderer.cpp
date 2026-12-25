// The renderer's face. What it asks of Windows is in direct3d.cpp.
#include "render/renderer.h"

#include "render/direct3d.h"
#include "render/pipeline.h"
#include "render/scene.h"
#include "render/shader.h"

#include <nvrhi/nvrhi.h>

#include <cstddef>
#include <cstring>
#include <optional>
#include <utility>

namespace orrery::render {

// What shows where nothing is drawn, which is 13, 13, 15 in a picture's bytes.
const nvrhi::Color background(13 / 255.0f, 13 / 255.0f, 15 / 255.0f, 1);

// The fewest and the most pixels a side of an eye has.
constexpr int smallestSide = 16;
constexpr int largestSide = 8192;


// Every pipeline the renderer draws with.
static std::vector<Listed> listed() {
    auto attribute = [](const char* name, size_t offset) {
        return nvrhi::VertexAttributeDesc()
            .setName(name)
            .setFormat(nvrhi::Format::RGB32_FLOAT)
            .setOffset(uint32_t(offset))
            .setElementStride(sizeof(Vertex));
    };

    Listed surface{"surface", "surface.slang", "vertex", "pixel"};
    surface.colours = {colourFormat, normalFormat, objectFormat};
    surface.depth = depthFormat;
    surface.attributes = {
        attribute("POSITION", offsetof(Vertex, position)),
        attribute("NORMAL", offsetof(Vertex, normal)),
    };
    surface.bindings = {
        nvrhi::BindingLayoutItem::PushConstants(0, sizeof(SurfacePush)),
        nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0),
    };

    Listed layer{"layer", "layer.slang", "vertex", "pixel"};
    layer.colours = {pictureFormat};
    layer.bindings = {
        nvrhi::BindingLayoutItem::PushConstants(0, sizeof(LayerPush)),
        nvrhi::BindingLayoutItem::Texture_SRV(0),
        nvrhi::BindingLayoutItem::Texture_SRV(1),
        nvrhi::BindingLayoutItem::Texture_SRV(2),
    };

    return {surface, layer};
}


struct Renderer::Inside {
    // First, so that everything else is let go before it.
    direct3d::Device device;
    Pipelines pipelines;
    Scene scene;
    nvrhi::CommandListHandle commands;
};


// What's said when the card can't make a picture or give it back.
static Error lost() {
    const char* advice = "The graphics card couldn't make the picture. Restart the program, or "
                         "update its driver.";
    return {"notFound", "gpu", advice, "", ""};
}


Eye::Eye(std::unique_ptr<Buffers> buffers) : buffers(std::move(buffers)) {}


Eye::~Eye() = default;


// Opens a renderer on the card direct3d chooses, with every pipeline made.
Result<std::unique_ptr<Renderer>> Renderer::open(Models& models, Cache& cache, bool software) {
    auto device = direct3d::open(software);
    if (!device.ok()) {
        return device.error();
    }

    nvrhi::IDevice& card = *device.value().nvrhi;
    Pipelines pipelines(card, Shaders(direct3d::shaders(), cache), listed());
    auto made = pipelines.make();
    if (!made.ok()) {
        return made.error();
    }

    auto commands = card.createCommandList();
    Inside parts{std::move(device.value()), std::move(pipelines), {models}, commands};
    auto inside = std::make_unique<Inside>(std::move(parts));

    return std::unique_ptr<Renderer>(new Renderer(std::move(inside)));
}


Renderer::Renderer(std::unique_ptr<Inside> inside) : inside(std::move(inside)) {}


// The card may still be drawing with what's about to be let go.
Renderer::~Renderer() { inside->device.nvrhi->waitForIdle(); }


// The card this renderer is open on.
const Gpu& Renderer::gpu() const { return inside->device.gpu; }


Result<bool> Renderer::reload() { return inside->pipelines.reload(); }


// Sends what's on the command list to the card, and lets go of what finished lists were holding.
static void run(nvrhi::IDevice& device, nvrhi::ICommandList& commands) {
    commands.close();
    device.executeCommandList(&commands);
    device.runGarbageCollection();
}


void Renderer::refresh(const World& world) {
    nvrhi::IDevice& device = *inside->device.nvrhi;

    inside->commands->open();
    inside->scene.refresh(device, *inside->commands, world);
    run(device, *inside->commands);
}


// Why a side of an eye can't be that long, or nothing when it can.
static std::optional<Error> refused(const char* side, int length) {
    if (length >= smallestSide && length <= largestSide) {
        return std::nullopt;
    }

    auto want = std::to_string(smallestSide) + " to " + std::to_string(largestSide);
    auto got = std::to_string(length);
    return Error{"range", side, "That side of a capture is too short or too long.", want, got};
}


// A texture of the eye's size that's drawn into, then read by a shader or copied. A texture is
// cleared fastest, and without a warning, to the colour it was made with.
static nvrhi::TextureHandle target(nvrhi::IDevice& device,
                                   const Buffers& eye,   // for its size
                                   nvrhi::Format format, // of its pixels
                                   nvrhi::Color cleared, // and what they're cleared to
                                   nvrhi::ResourceStates state, const char* name) {
    auto description = nvrhi::TextureDesc()
                           .setWidth(eye.width)
                           .setHeight(eye.height)
                           .setFormat(format)
                           .setIsRenderTarget(true)
                           .setClearValue(cleared)
                           .enableAutomaticStateTracking(state)
                           .setDebugName(name);
    return device.createTexture(description);
}


std::unique_ptr<Eye> Renderer::eye(int width, int height) {
    if (refused("width", width) || refused("height", height)) {
        return nullptr;
    }

    nvrhi::IDevice& device = *inside->device.nvrhi;
    auto buffers = std::make_unique<Buffers>();
    Buffers& eye = *buffers;
    eye.width = width;
    eye.height = height;

    auto drawn = nvrhi::ResourceStates::RenderTarget;
    eye.colour = target(device, eye, colourFormat, nvrhi::Color(0), drawn, "colour");
    eye.normal = target(device, eye, normalFormat, nvrhi::Color(0), drawn, "normal");
    eye.object = target(device, eye, objectFormat, nvrhi::Color(0), drawn, "object");
    auto kept = nvrhi::ResourceStates::DepthWrite;
    eye.depth = target(device, eye, depthFormat, nvrhi::Color(0), kept, "depth");
    eye.picture = target(device, eye, pictureFormat, background, drawn, "picture");

    auto readable = nvrhi::CpuAccessMode::Read;
    if (eye.object && eye.picture) {
        eye.objectCopy = device.createStagingTexture(eye.object->getDesc(), readable);
        eye.pictureCopy = device.createStagingTexture(eye.picture->getDesc(), readable);
    }
    if (!eye.colour || !eye.normal || !eye.depth || !eye.objectCopy || !eye.pictureCopy) {
        return nullptr;
    }

    auto surfaces = nvrhi::FramebufferDesc()
                        .addColorAttachment(eye.colour)
                        .addColorAttachment(eye.normal)
                        .addColorAttachment(eye.object)
                        .setDepthAttachment(eye.depth);
    eye.surfaces = device.createFramebuffer(surfaces);
    auto finished = nvrhi::FramebufferDesc().addColorAttachment(eye.picture);
    eye.finished = device.createFramebuffer(finished);

    auto reads = nvrhi::BindingSetDesc()
                     .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(LayerPush)))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(0, eye.colour))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(1, eye.normal))
                     .addItem(nvrhi::BindingSetItem::Texture_SRV(2, eye.object));
    eye.layer = device.createBindingSet(reads, inside->pipelines.find("layer").layout);
    if (!eye.surfaces || !eye.finished || !eye.layer) {
        return nullptr;
    }

    // Blank and with no object until it's drawn, whatever the card's memory held.
    inside->commands->open();
    inside->commands->clearTextureFloat(eye.picture, nvrhi::AllSubresources, background);
    inside->commands->clearTextureUInt(eye.object, nvrhi::AllSubresources, 0);
    run(device, *inside->commands);

    return std::unique_ptr<Eye>(new Eye(std::move(buffers)));
}


// Draws the surfaces, then puts the layer asked for in the picture. It uses only what open made, so
// that nothing is compiled while a frame is drawn.
Result<Ok> Renderer::draw(Eye& eye, const View& view, Layer layer) {
    nvrhi::IDevice& device = *inside->device.nvrhi;
    nvrhi::ICommandList& commands = *inside->commands;
    Buffers& buffers = *eye.buffers;

    commands.open();
    const auto& pipeline = inside->pipelines.find("surface");
    auto filled = surfaces(device, commands, inside->scene, pipeline, buffers, view);
    if (!filled.ok()) {
        run(device, commands);
        return filled.error();
    }

    // The viewport and the scissor are no part of a pipeline, so every draw sets them.
    auto whole = buffers.finished->getFramebufferInfo().getViewport();
    auto drawing = nvrhi::GraphicsState()
                       .setPipeline(inside->pipelines.find("layer").pipeline)
                       .setFramebuffer(buffers.finished)
                       .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(whole))
                       .addBindingSet(buffers.layer);
    commands.setGraphicsState(drawing);

    LayerPush push{{background.r, background.g, background.b, background.a}, 0};
    push.normal = layer == Layer::normal;
    commands.setPushConstants(&push, sizeof(push));
    commands.draw(nvrhi::DrawArguments().setVertexCount(3));
    run(device, commands);

    return Ok{};
}


// Copies a texture with 4 bytes a pixel back from the card, with no padding between its rows.
static Result<std::vector<uint8_t>> pull(nvrhi::IDevice& device,
                                         nvrhi::ICommandList& commands, // closed, and left so
                                         nvrhi::ITexture* from, nvrhi::IStagingTexture* to) {
    commands.open();
    commands.copyTexture(to, nvrhi::TextureSlice(), from, nvrhi::TextureSlice());
    run(device, commands);

    // Waits for the card to finish the copy.
    size_t pitch = 0;
    auto readable = nvrhi::CpuAccessMode::Read;
    void* mapped = device.mapStagingTexture(to, nvrhi::TextureSlice(), readable, &pitch);
    if (!mapped) {
        return lost();
    }

    size_t row = size_t(from->getDesc().width) * 4;
    size_t height = from->getDesc().height;
    std::vector<uint8_t> bytes(row * height);

    // The card pads each row out, so they're copied one at a time.
    auto start = static_cast<const uint8_t*>(mapped);
    for (size_t line = 0; line < height; line++) {
        std::memcpy(&bytes[line * row], start + line * pitch, row);
    }

    device.unmapStagingTexture(to);
    return bytes;
}


Result<Picture> Renderer::read(Eye& eye) {
    Buffers& buffers = *eye.buffers;
    nvrhi::IDevice& device = *inside->device.nvrhi;
    auto bytes = pull(device, *inside->commands, buffers.picture, buffers.pictureCopy);
    if (!bytes.ok()) {
        return bytes.error();
    }

    return Picture{buffers.width, buffers.height, std::move(bytes.value())};
}


Result<std::vector<Id>> Renderer::ids(Eye& eye) {
    Buffers& buffers = *eye.buffers;
    auto bytes = pull(*inside->device.nvrhi, *inside->commands, buffers.object, buffers.objectCopy);
    if (!bytes.ok()) {
        return bytes.error();
    }

    std::vector<Id> found(bytes.value().size() / sizeof(uint32_t));
    for (size_t pixel = 0; pixel < found.size(); pixel++) {
        uint32_t number = 0;
        std::memcpy(&number, &bytes.value()[pixel * sizeof(number)], sizeof(number));
        if (number > 0) {
            found[pixel] = buffers.drawn[number - 1];
        }
    }

    return found;
}


Result<Picture> Renderer::capture(const View& view, int width, int height, Layer layer) {
    if (auto error = refused("width", width)) {
        return *error;
    }
    if (auto error = refused("height", height)) {
        return *error;
    }

    auto fresh = eye(width, height);
    if (!fresh) {
        return lost();
    }

    auto drawn = draw(*fresh, view, layer);
    if (!drawn.ok()) {
        return drawn.error();
    }

    return read(*fresh);
}

} // namespace orrery::render
