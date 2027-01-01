// Fills an eye's buffers with the surfaces of a scene.
#include "render/scene.h"

#include <cmath>
#include <cstring>
#include <utility>

namespace orrery::render {
namespace {

// Where one object is, as surface.slang reads it. view takes the model to the camera's own axes, a
// row for each, and normal takes its normals into the world.
struct Instance {
    float view[3][4];
    float normal[3][4];
};

} // namespace


Lens lens(const View& view, int width, int height) {
    Quat turn = unit(view.rotation);
    Lens camera{{}, view.position, {}};
    camera.axes[0] = rotate(turn, {1, 0, 0});
    camera.axes[1] = rotate(turn, {0, 1, 0});
    camera.axes[2] = rotate(turn, {0, 0, 1});

    // Reversed depth with no more than the near and far planes between: 1 at nearest, 0 at
    // farthest.
    double high = 1 / std::tan(view.angle * radiansPerDegree / 2);
    double wide = high * height / width;
    double deep = view.farthest - view.nearest;
    camera.projection[0] = float(wide);
    camera.projection[1] = float(high);
    camera.projection[2] = float(view.nearest / deep);
    camera.projection[3] = float(view.nearest * view.farthest / deep);

    return camera;
}


void rows(const Mat4& pose, const Lens& camera, float view[3][4]) {
    Vec3 from = Vec3{pose.cell[12], pose.cell[13], pose.cell[14]} - camera.position;

    for (int row = 0; row < 3; row++) {
        Vec3 axis = camera.axes[row];
        for (int column = 0; column < 3; column++) {
            const double* cell = pose.cell + column * 4;
            view[row][column] = float(dot(axis, Vec3{cell[0], cell[1], cell[2]}));
        }
        view[row][3] = float(dot(axis, from));
    }
}


// Where an object is, and how its normals turn, as surface.slang reads it.
static Instance place(const Mat4& pose, const Lens& camera) {
    const double* cell = pose.cell;
    Vec3 columns[3]{// Where the object's own X, Y and Z go.
                    {cell[0], cell[1], cell[2]},
                    {cell[4], cell[5], cell[6]},
                    {cell[8], cell[9], cell[10]}};

    // A normal goes through the cofactors of the object's matrix, which keeps it square to its
    // face under skew and uneven scale. A mirrored object turns their sign.
    double sign = dot(columns[0], cross(columns[1], columns[2])) < 0 ? -1 : 1;
    Vec3 cofactors[3]{
        cross(columns[1], columns[2]) * sign,
        cross(columns[2], columns[0]) * sign,
        cross(columns[0], columns[1]) * sign,
    };

    Instance instance{};
    rows(pose, camera, instance.view);

    for (int column = 0; column < 3; column++) {
        instance.normal[0][column] = float(cofactors[column].x);
        instance.normal[1][column] = float(cofactors[column].y);
        instance.normal[2][column] = float(cofactors[column].z);
    }

    return instance;
}


Result<Instances> surfaces(nvrhi::IDevice& device,
                           nvrhi::ICommandList& commands, // open, and left open
                           Scene& scene,                  // what to draw
                           const Pipelines::Made& pipeline, Buffers& eye, const View& view) {
    commands.clearTextureFloat(eye.colour, nvrhi::AllSubresources, nvrhi::Color(0));
    commands.clearTextureFloat(eye.normal, nvrhi::AllSubresources, nvrhi::Color(0));
    commands.clearTextureUInt(eye.object, nvrhi::AllSubresources, 0);
    // Nearest is 1 and farthest is 0, which spends a float's precision where a camera needs it.
    commands.clearDepthStencilTexture(eye.depth, nvrhi::AllSubresources, true, 0, false, 0);

    Lens camera = lens(view, eye.width, eye.height);

    // The objects of each model, as each model is drawn once with all of them.
    std::map<Id, std::vector<std::pair<Id, const Mat4*>>> groups;
    for (const auto& [object, placed] : scene.objects) {
        groups[placed.model].push_back({object, &placed.pose});
    }
    // One with no mesh on the card yet, or none at all, is left out of both loops below.
    auto unready = [&](const auto& group) { return !scene.shapes.at(group.first).vertices; };
    std::erase_if(groups, unready);

    std::vector<Instance> instances;
    Instances placed;
    eye.drawn.clear();
    for (const auto& [asset, group] : groups) {
        for (const auto& [object, pose] : group) {
            instances.push_back(place(*pose, camera));
            eye.drawn.push_back(object);

            // The very matrix the surface is drawn with, so that a shadow can't disagree with the
            // picture. A mask of 0, as it starts, is met by no ray.
            nvrhi::rt::InstanceDesc traced;
            std::memcpy(traced.transform, instances.back().view, sizeof(traced.transform));
            traced.setInstanceMask(0xFF).setBLAS(scene.shapes.at(asset).traced);
            placed.push_back(traced);
        }
    }

    if (instances.empty()) {
        return placed;
    }

    if (instances.size() > scene.capacity) {
        auto description = nvrhi::BufferDesc()
                               .setByteSize(instances.size() * sizeof(Instance))
                               .setStructStride(sizeof(Instance))
                               .enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource)
                               .setDebugName("instances");
        auto buffer = device.createBuffer(description);

        nvrhi::BindingSetHandle bound;
        if (buffer) {
            auto items = nvrhi::BindingSetDesc()
                             .addItem(nvrhi::BindingSetItem::PushConstants(0, sizeof(SurfacePush)))
                             .addItem(nvrhi::BindingSetItem::StructuredBuffer_SRV(0, buffer));
            bound = device.createBindingSet(items, pipeline.layout);
        }
        if (!bound) {
            const char* advice = "The graphics card couldn't make room for the scene's objects. "
                                 "Restart the program, or update its driver.";
            return Error{"notFound", "gpu", advice, "", ""};
        }

        scene.instances = buffer;
        scene.bound = bound;
        scene.capacity = instances.size();
    }

    commands.writeBuffer(scene.instances, instances.data(), instances.size() * sizeof(Instance));

    SurfacePush push{};
    for (int number = 0; number < 4; number++) {
        push.projection[number] = camera.projection[number];
    }
    for (int row = 0; row < 3; row++) {
        push.axes[row][0] = float(camera.axes[row].x);
        push.axes[row][1] = float(camera.axes[row].y);
        push.axes[row][2] = float(camera.axes[row].z);
    }

    auto whole = eye.surfaces->getFramebufferInfo().getViewport();
    for (const auto& [asset, group] : groups) {
        const Shape& shape = scene.shapes.at(asset);
        auto indices = nvrhi::IndexBufferBinding().setBuffer(shape.indices);
        indices.setFormat(nvrhi::Format::R32_UINT);
        auto drawing = nvrhi::GraphicsState()
                           .setPipeline(pipeline.pipeline)
                           .setFramebuffer(eye.surfaces)
                           .setViewport(nvrhi::ViewportState().addViewportAndScissorRect(whole))
                           .addBindingSet(scene.bound)
                           .addVertexBuffer(nvrhi::VertexBufferBinding().setBuffer(shape.vertices))
                           .setIndexBuffer(indices);
        commands.setGraphicsState(drawing);

        // Every object of the model is drawn at once. SV_InstanceID starts at 0 in each draw, so
        // where the model's objects start goes in the push constants.
        auto count = uint32_t(group.size());
        for (const auto& part : shape.parts) {
            const Surface& surface = shape.surfaces[part.surface];
            for (int channel = 0; channel < 4; channel++) {
                push.colour[channel] = surface.colour[channel];
            }
            commands.setPushConstants(&push, sizeof(push));

            auto arguments = nvrhi::DrawArguments().setVertexCount(part.count);
            arguments.setInstanceCount(count);
            arguments.setStartIndexLocation(part.first);
            commands.drawIndexed(arguments);
        }

        push.first += count;
    }

    return placed;
}

} // namespace orrery::render
