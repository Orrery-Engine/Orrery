// Draws a line round each outlined object's shape over an eye's picture. The outlined objects are
// drawn again by themselves, so that each one's whole shape is there whatever stands in front, and
// one pass over the picture then finds the edges.
#include "render/scene.h"

#include <map>
#include <utility>

namespace orrery::render {
namespace {

// Where one outlined object is, as mark.slang reads it. outline is its place in the list, plus one.
struct Instance {
    float view[3][4];
    uint32_t outline;
};

} // namespace


// The outline an object is inside of: its own, or else that of the nearest object above it that has
// one. 0 when there's none.
static uint32_t within(const std::map<Id, uint32_t>& numbers, const Scene& scene, Id object) {
    while (object) {
        if (auto found = numbers.find(object); found != numbers.end()) {
            return found->second;
        }

        if (auto placed = scene.objects.find(object); placed != scene.objects.end()) {
            object = placed->second.parent;
        } else if (auto bare = scene.bare.find(object); bare != scene.bare.end()) {
            object = bare->second;
        } else {
            object = Id{};
        }
    }

    return 0;
}


// A buffer for this many of something as a shader reads them, or nothing when the card can't.
static nvrhi::BufferHandle listOf(nvrhi::IDevice& device, size_t count,
                                  size_t size, // of one of them, in bytes
                                  const char* name) {
    auto description = nvrhi::BufferDesc()
                           .setByteSize(count * size)
                           .setStructStride(uint32_t(size))
                           .enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource)
                           .setDebugName(name);
    return device.createBuffer(description);
}


// Makes what the outlined objects are drawn into, which an eye keeps once it has had an outline.
static bool prepare(nvrhi::IDevice& device, Buffers& eye) {
    auto wanted = nvrhi::TextureDesc()
                      .setWidth(eye.width)
                      .setHeight(eye.height)
                      .setDimension(nvrhi::TextureDimension::Texture2DMS)
                      .setSampleCount(outlineSamples)
                      .setIsRenderTarget(true)
                      .setClearValue(nvrhi::Color(0));
    auto marks = wanted;
    marks.setFormat(objectFormat).setDebugName("marks");
    marks.enableAutomaticStateTracking(nvrhi::ResourceStates::RenderTarget);
    auto depth = wanted;
    depth.setFormat(depthFormat).setDebugName("mark depth");
    depth.enableAutomaticStateTracking(nvrhi::ResourceStates::DepthWrite);

    auto drawn = device.createTexture(marks);
    auto kept = device.createTexture(depth);
    if (!drawn || !kept) {
        return false;
    }

    auto both = nvrhi::FramebufferDesc().addColorAttachment(drawn).setDepthAttachment(kept);
    auto framebuffer = device.createFramebuffer(both);
    if (!framebuffer) {
        return false;
    }

    eye.marks = drawn;
    eye.markDepth = kept;
    eye.marking = framebuffer;
    return true;
}


Result<Ok> outlines(nvrhi::IDevice& device,
                    nvrhi::ICommandList& commands, // open, and left open
                    Scene& scene,                  // what the outlined objects are in
                    const Pipelines::Made& mark,   // draws their shapes
                    const Pipelines::Made& line,   // and then the lines round them
                    Buffers& eye, const View& view, std::span<const Overlay::Outline> wanted) {
    Error full{"notFound", "gpu",
               "The graphics card couldn't make room to draw the outlines. Restart the program, or "
               "update its driver.",
               "", ""};

    // An object listed twice keeps its first place.
    std::map<Id, uint32_t> numbers;
    std::vector<nvrhi::Color> inks;
    for (const auto& outline : wanted) {
        const Colour& colour = outline.colour;
        inks.push_back({colour.red, colour.green, colour.blue, colour.alpha});
        numbers.try_emplace(outline.object, uint32_t(inks.size()));
    }

    // The outlined objects of each model, as each model is drawn once with all of them.
    std::map<Id, std::vector<std::pair<const Mat4*, uint32_t>>> groups;
    for (const auto& [object, placed] : scene.objects) {
        uint32_t number = within(numbers, scene, object);
        if (number && scene.shapes.at(placed.model).vertices) {
            groups[placed.model].push_back({&placed.pose, number});
        }
    }
    if (groups.empty()) {
        return Ok{};
    }

    Lens camera = lens(view, eye.width, eye.height);

    std::vector<Instance> instances;
    for (const auto& [asset, group] : groups) {
        for (const auto& [pose, number] : group) {
            Instance instance{};
            rows(*pose, camera, instance.view);
            instance.outline = number;
            instances.push_back(instance);
        }
    }

    if (!eye.marking && !prepare(device, eye)) {
        return full;
    }

    if (instances.size() > scene.markedCapacity) {
        auto buffer = listOf(device, instances.size(), sizeof(Instance), "outlined");
        if (!buffer) {
            return full;
        }

        scene.marked = buffer;
        scene.markedCapacity = instances.size();
    }

    if (inks.size() > scene.inkCapacity) {
        auto buffer = listOf(device, inks.size(), sizeof(nvrhi::Color), "inks");
        if (!buffer) {
            return full;
        }

        scene.inks = buffer;
        scene.inkCapacity = inks.size();
    }

    // Made for this frame, as light's are.
    auto placing = nvrhi::BindingSetDesc()
                       .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(MarkPush)))
                       .addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, scene.marked));
    auto reading = nvrhi::BindingSetDesc()
                       .addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, scene.inks))
                       .addItem(nvrhi::BindingSetItem::Texture_SRV(1, eye.marks));
    auto places = device.createBindingSet(placing, mark.layout);
    auto reads = device.createBindingSet(reading, line.layout);
    if (!places || !reads) {
        return full;
    }

    commands.writeBuffer(scene.marked, instances.data(), instances.size() * sizeof(Instance));
    commands.writeBuffer(scene.inks, inks.data(), inks.size() * sizeof(nvrhi::Color));
    commands.clearTextureUInt(eye.marks, nvrhi::AllSubresources, 0);
    commands.clearDepthStencilTexture(eye.markDepth, nvrhi::AllSubresources, true, 0, false, 0);

    MarkPush push{};
    for (int number = 0; number < 4; number++) {
        push.projection[number] = camera.projection[number];
    }

    auto shapes = eye.marking->getFramebufferInfo().getViewport();
    for (const auto& [asset, group] : groups) {
        const Shape& shape = scene.shapes.at(asset);
        auto indices = nvrhi::IndexBufferBinding().setBuffer(shape.indices);
        indices.setFormat(nvrhi::Format::R32_UINT);
        auto drawing = nvrhi::GraphicsState()
                           .setPipeline(mark.pipeline)
                           .setFramebuffer(eye.marking)
                           .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(shapes))
                           .addBindingSet(places)
                           .addVertexBuffer(nvrhi::VertexBufferBinding().setBuffer(shape.vertices))
                           .setIndexBuffer(indices);
        commands.setGraphicsState(drawing);
        commands.setPushConstants(&push, sizeof(push));

        auto count = uint32_t(group.size());
        for (const auto& part : shape.parts) {
            auto arguments = nvrhi::DrawArguments().setVertexCount(part.count);
            arguments.setInstanceCount(count);
            arguments.setStartIndexLocation(part.first);
            commands.drawIndexed(arguments);
        }

        push.first += count;
    }

    auto whole = eye.finished->getFramebufferInfo().getViewport();
    auto drawing = nvrhi::GraphicsState()
                       .setPipeline(line.pipeline)
                       .setFramebuffer(eye.finished)
                       .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(whole))
                       .addBindingSet(reads);
    commands.setGraphicsState(drawing);
    commands.draw(nvrhi::DrawArguments().setVertexCount(3));

    return Ok{};
}

} // namespace orrery::render
