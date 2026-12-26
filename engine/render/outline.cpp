// Draws a line round each outlined object's shape over an eye's picture. The outlined objects are
// drawn again by themselves, so that each one's whole shape is there whatever stands in front, and
// one pass over the picture then finds the edges.
#include "render/scene.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <utility>

namespace orrery::render {
namespace {

// Pixels past a shape that its line and ring can reach, as outline.slang draws them.
constexpr int reach = 3;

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


// The pixels that hold where this box lands, with room for a line round it. Nothing when a corner
// is nearer than the camera draws, as there's no saying where such a one lands.
static std::optional<nvrhi::Rect> landing(const Box& box,
                                          const Mat4& pose, // the object's, which places the box
                                          const Lens& camera, double nearest,
                                          int width, // of the picture, as height is
                                          int height) {
    nvrhi::Rect area(width, 0, height, 0);
    for (int corner = 0; corner < 8; corner++) {
        Vec3 at{corner & 1 ? box.most.x : box.least.x, //
                corner & 2 ? box.most.y : box.least.y, //
                corner & 4 ? box.most.z : box.least.z};
        Vec3 from = pose * at - camera.position;
        double ahead = -dot(camera.axes[2], from);
        if (ahead < nearest) {
            return std::nullopt;
        }

        double right = dot(camera.axes[0], from) * camera.projection[0] / ahead;
        double up = dot(camera.axes[1], from) * camera.projection[1] / ahead;

        // Held to the picture while still a double, as a corner can land too far off for an int.
        double x = std::clamp((1 + right) * width / 2, -double(reach), double(width + reach));
        double y = std::clamp((1 - up) * height / 2, -double(reach), double(height + reach));
        area.minX = std::min(area.minX, std::max(int(std::floor(x)) - reach, 0));
        area.maxX = std::max(area.maxX, std::min(int(std::ceil(x)) + reach, width));
        area.minY = std::min(area.minY, std::max(int(std::floor(y)) - reach, 0));
        area.maxY = std::max(area.maxY, std::min(int(std::ceil(y)) + reach, height));
    }

    return area;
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
    nvrhi::Rect picture(eye.width, eye.height);
    nvrhi::Rect area(eye.width, 0, eye.height, 0); // of the picture, where lines can show
    for (const auto& [asset, group] : groups) {
        const Box& box = scene.shapes.at(asset).box;
        for (const auto& [pose, number] : group) {
            Instance instance{};
            rows(*pose, camera, instance.view);
            instance.outline = number;
            instances.push_back(instance);

            auto held = landing(box, *pose, camera, view.nearest, eye.width, eye.height);
            nvrhi::Rect one = held.value_or(picture);
            area.minX = std::min(area.minX, one.minX);
            area.maxX = std::max(area.maxX, one.maxX);
            area.minY = std::min(area.minY, one.minY);
            area.maxY = std::max(area.maxY, one.maxY);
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

    // Every outlined shape is off to one side.
    if (area.minX >= area.maxX || area.minY >= area.maxY) {
        return Ok{};
    }

    // The pass reads many samples for each pixel, so it's kept to where the lines can be.
    auto whole = eye.finished->getFramebufferInfo().getViewport();
    auto drawing = nvrhi::GraphicsState()
                       .setPipeline(line.pipeline)
                       .setFramebuffer(eye.finished)
                       .setViewport(nvrhi::ViewportState().addViewport(whole).addScissorRect(area))
                       .addBindingSet(reads);
    commands.setGraphicsState(drawing);
    commands.draw(nvrhi::DrawArguments().setVertexCount(3));

    return Ok{};
}

} // namespace orrery::render
