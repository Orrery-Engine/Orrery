// The renderer's face. What it asks of Windows is in direct3d.cpp.
#include "render/renderer.h"

#include "render/direct3d.h"
#include "render/eye.h"
#include "render/pipeline.h"
#include "render/scene.h"
#include "render/screen.h"
#include "render/shader.h"

#include <nvrhi/nvrhi.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <map>
#include <optional>
#include <utility>

namespace orrery::render {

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

    Listed light{"light", "light.slang", "vertex", "pixel"};
    light.colours = {pictureFormat};
    light.bindings = {
        nvrhi::BindingLayoutItem::PushConstants(0, sizeof(LightPush)),
        nvrhi::BindingLayoutItem::Texture_SRV(0),
        nvrhi::BindingLayoutItem::Texture_SRV(1),
        nvrhi::BindingLayoutItem::Texture_SRV(2),
        nvrhi::BindingLayoutItem::Texture_SRV(3),
        nvrhi::BindingLayoutItem::RayTracingAccelStruct(4),
        nvrhi::BindingLayoutItem::StructuredBuffer_SRV(5),
    };

    Listed stroke{"stroke", "overlay.slang", "vertex", "pixel"};
    stroke.colours = {pictureFormat};
    stroke.blended = true;
    stroke.bindings = {
        nvrhi::BindingLayoutItem::PushConstants(0, sizeof(OverlayPush)),
        nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0),
        nvrhi::BindingLayoutItem::Texture_SRV(1),
    };

    Listed mark{"mark", "mark.slang", "vertex", "pixel"};
    mark.colours = {objectFormat};
    mark.depth = depthFormat;
    mark.samples = outlineSamples;
    mark.attributes = {surface.attributes[0]};
    mark.bindings = {
        nvrhi::BindingLayoutItem::PushConstants(0, sizeof(MarkPush)),
        nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0),
    };

    Listed outline{"outline", "outline.slang", "vertex", "pixel"};
    outline.colours = {pictureFormat};
    outline.blended = true;
    outline.bindings = {
        nvrhi::BindingLayoutItem::StructuredBuffer_SRV(0),
        nvrhi::BindingLayoutItem::Texture_SRV(1),
    };

    return {surface, layer, light, stroke, mark, outline};
}


struct Renderer::Inside {
    // First, so that everything else is let go before it.
    direct3d::Device device;
    Pipelines pipelines;
    Scene scene;
    nvrhi::CommandListHandle commands;
    // Each window shown in, by its handle. Last, so that they go while the device is there.
    std::map<void*, std::unique_ptr<Screen>> screens;
};


// What's said when the card can't make a picture or give it back.
static Error unmade() {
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
    if (auto gone = direct3d::removed(card)) {
        return *gone;
    }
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


// The card is asked before the disk, or with nothing changed this would say all is well.
Result<bool> Renderer::reload() {
    nvrhi::IDevice& device = *inside->device.nvrhi;
    if (auto gone = direct3d::removed(device)) {
        return *gone;
    }

    auto reloaded = inside->pipelines.reload();
    if (auto gone = direct3d::removed(device)) {
        return *gone;
    }

    return reloaded;
}


// Sends what's on the command list to the card, and lets go of what finished lists were holding.
static void run(nvrhi::IDevice& device, nvrhi::ICommandList& commands) {
    commands.close();
    device.executeCommandList(&commands);
    device.runGarbageCollection();
}


void Renderer::refresh(const World& world) {
    nvrhi::IDevice& device = *inside->device.nvrhi;
    if (direct3d::removed(device)) {
        return;
    }

    inside->commands->open();
    inside->scene.refresh(device, *inside->commands, world);
    run(device, *inside->commands);
}


void Renderer::changed(const World& world, std::span<const Id> objects) {
    nvrhi::IDevice& device = *inside->device.nvrhi;
    if (direct3d::removed(device)) {
        return;
    }

    inside->commands->open();
    inside->scene.changed(device, *inside->commands, world, objects);
    run(device, *inside->commands);
}


std::vector<Error> Renderer::faults() const { return inside->scene.models.faults(); }


// Why a side of an eye can't be that long, or nothing when it can.
static std::optional<Error> refused(const char* side, int length) {
    if (length >= smallestSide && length <= largestSide) {
        return std::nullopt;
    }

    auto want = std::to_string(smallestSide) + " to " + std::to_string(largestSide);
    auto got = std::to_string(length);
    return Error{"range", side, "That side of a capture is too short or too long.", want, got};
}


std::unique_ptr<Eye> Renderer::eye(int width, int height) {
    if (refused("width", width) || refused("height", height)) {
        return nullptr;
    }

    nvrhi::IDevice& device = *inside->device.nvrhi;
    if (direct3d::removed(device)) {
        return nullptr;
    }

    nvrhi::ICommandList& commands = *inside->commands;
    auto layer = inside->pipelines.find("layer").layout;

    commands.open();
    auto buffers = allocate(device, commands, layer, width, height);
    run(device, commands);

    if (!buffers) {
        return nullptr;
    }

    return std::unique_ptr<Eye>(new Eye(std::move(buffers)));
}


// Puts an eye's colours or normals in its picture.
static void plain(nvrhi::ICommandList& commands, // open, and left open
                  const Pipelines::Made& pipeline, Buffers& eye, Layer layer) {
    // The viewport and the scissor are no part of a pipeline, so every draw sets them.
    auto whole = eye.finished->getFramebufferInfo().getViewport();
    auto drawing = nvrhi::GraphicsState()
                       .setPipeline(pipeline.pipeline)
                       .setFramebuffer(eye.finished)
                       .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(whole))
                       .addBindingSet(eye.layer);
    commands.setGraphicsState(drawing);

    LayerPush push{{background.r, background.g, background.b, background.a}, 0};
    push.normal = layer == Layer::normal;
    commands.setPushConstants(&push, sizeof(push));
    commands.draw(nvrhi::DrawArguments().setVertexCount(3));
}


// Draws the surfaces, then lights them or puts the layer asked for in the picture, then draws the
// overlay over that. It uses only what open made, so that nothing is compiled while a frame is
// drawn.
Result<Ok> Renderer::draw(Eye& eye, const View& view, const Overlay& overlay, Layer layer) {
    nvrhi::IDevice& device = *inside->device.nvrhi;
    nvrhi::ICommandList& commands = *inside->commands;
    Buffers& buffers = *eye.buffers;
    if (auto gone = direct3d::removed(device)) {
        return *gone;
    }

    commands.open();
    const auto& pipeline = inside->pipelines.find("surface");
    auto filled = surfaces(device, commands, inside->scene, pipeline, buffers, view);
    if (!filled.ok()) {
        run(device, commands);
        return direct3d::removed(device).value_or(filled.error());
    }

    // Lamps light nothing until job 49, so until then a level with no sun shows its flat colours as
    // lit, or a room with only lamps would be black. Job 49 takes this out.
    bool flat = layer == Layer::lit && inside->scene.suns.empty();

    // With nothing drawn there's nothing to light or to trace, and the layer pass leaves the
    // picture blank.
    bool lit = (layer == Layer::lit || layer == Layer::light) && !flat && !filled.value().empty();
    if (lit) {
        const auto& lighting = inside->pipelines.find("light");
        const auto& placed = filled.value();
        auto shone = light(device, commands, inside->scene, lighting, buffers, view, placed);
        if (!shone.ok()) {
            run(device, commands);
            return direct3d::removed(device).value_or(shone.error());
        }
    } else {
        plain(commands, inside->pipelines.find("layer"), buffers, layer);
    }

    // Before the strokes, so that a gizmo stays on top of an outline.
    if (!overlay.outlines.empty()) {
        const auto& mark = inside->pipelines.find("mark");
        const auto& line = inside->pipelines.find("outline");
        auto ringed = outlines(device, commands, inside->scene, mark, line, buffers,
                               view, // of the same frame as the picture
                               overlay.outlines);
        if (!ringed.ok()) {
            run(device, commands);
            return direct3d::removed(device).value_or(ringed.error());
        }
    }

    if (!overlay.strokes.empty()) {
        const auto& line = inside->pipelines.find("stroke");
        auto drawn = strokes(device, commands, inside->scene, line, buffers, view, overlay.strokes);
        if (!drawn.ok()) {
            run(device, commands);
            return direct3d::removed(device).value_or(drawn.error());
        }
    }

    run(device, commands);
    if (auto gone = direct3d::removed(device)) {
        return *gone;
    }

    return Ok{};
}


// Copies a texture with 4 bytes a pixel back from the card, with no padding between its rows.
static Result<std::vector<uint8_t>> pull(nvrhi::IDevice& device,
                                         nvrhi::ICommandList& commands, // closed, and left so
                                         nvrhi::ITexture* from, nvrhi::IStagingTexture* to) {
    if (auto gone = direct3d::removed(device)) {
        return *gone;
    }

    commands.open();
    commands.copyTexture(to, nvrhi::TextureSlice(), from, nvrhi::TextureSlice());
    run(device, commands);

    // Waits for the card to finish the copy.
    size_t pitch = 0;
    auto readable = nvrhi::CpuAccessMode::Read;
    void* mapped = device.mapStagingTexture(to, nvrhi::TextureSlice(), readable, &pitch);
    if (!mapped) {
        return direct3d::removed(device).value_or(unmade());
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

    // A card that went during the copy can have left anything in it.
    if (auto gone = direct3d::removed(device)) {
        return *gone;
    }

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
        return direct3d::removed(*inside->device.nvrhi).value_or(unmade());
    }

    auto drawn = draw(*fresh, view, {}, layer);
    if (!drawn.ok()) {
        return drawn.error();
    }

    return read(*fresh);
}


// The device everything is drawn with.
nvrhi::IDevice& device(Renderer& renderer) { return *renderer.inside->device.nvrhi; }


nvrhi::ITexture* picture(Eye& eye) { return eye.buffers->picture; }


// The window's next frame. A window that has gone has its swap chain let go here, as ~Window says
// nothing to the renderer.
Result<Frame> begin(Renderer& renderer, window::Window& window) {
    // Ahead of the size, so that a minimised window hears of it too.
    if (auto gone = direct3d::removed(device(renderer))) {
        return *gone;
    }

    auto& screens = renderer.inside->screens;
    std::erase_if(screens, [](const auto& each) { return !direct3d::alive(each.first); });

    // Read once, as a drag can change them while this runs.
    int width = window.width();
    int height = window.height();
    if (width < 1 || height < 1) {
        return Error{"busy", "window", "A window of no size has no frame to draw.", "", ""};
    }

    auto found = screens.find(window.handle());
    if (found == screens.end()) {
        auto made = Screen::open(device(renderer), window.handle(), width, height);
        if (!made.ok()) {
            return direct3d::removed(device(renderer)).value_or(made.error());
        }
        found = screens.emplace(window.handle(), std::move(made.value())).first;
    }

    return found->second->begin(width, height);
}


// Puts the window's frame on screen.
Result<Ok> present(Renderer& renderer, window::Window& window) {
    if (auto gone = direct3d::removed(device(renderer))) {
        return *gone;
    }

    auto found = renderer.inside->screens.find(window.handle());
    if (found == renderer.inside->screens.end()) {
        return Error{"invalid", "window", "begin hasn't given this window a frame.", "", ""};
    }

    return found->second->present();
}


Result<Ok> Renderer::show(window::Window& window, Eye& eye) {
    auto frame = begin(*this, window);
    if (!frame.ok()) {
        // busy is a window of no size, and there's nothing to show it.
        if (frame.error().code == "busy") {
            return Ok{};
        }
        return frame.error();
    }

    // The window can have changed size since the eye was made, so only what both have is copied.
    // begin left the rest as background.
    nvrhi::TextureSlice part;
    part.width = uint32_t(std::min(eye.buffers->width, frame.value().width));
    part.height = uint32_t(std::min(eye.buffers->height, frame.value().height));
    part.depth = 1;

    auto target = frame.value().target->getDesc().colorAttachments[0].texture;
    frame.value().list->copyTexture(target, part, picture(eye), part);

    return present(*this, window);
}

} // namespace orrery::render
