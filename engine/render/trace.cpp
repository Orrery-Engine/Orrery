// Makes and builds the ray tracing structures.
#include "render/trace.h"

#include <cstddef>

namespace orrery::render {

// createAccelStruct can give back a handle when the card had no room for the structure's buffer,
// and building that one crashes. A structure that has its buffer has a size.
static bool backed(nvrhi::IDevice& device, nvrhi::rt::IAccelStruct* made) {
    return made && device.getAccelStructMemoryRequirements(made).size > 0;
}


nvrhi::rt::AccelStructHandle structure(nvrhi::IDevice& device,
                                       nvrhi::ICommandList& commands, // open, and left open
                                       const Model& model, const Shape& shape) {
    // Built once and searched at every lit pixel, so it's built to be fast to search.
    nvrhi::rt::AccelStructDesc description;
    description.setDebugName("mesh");
    description.setBuildFlags(nvrhi::rt::AccelStructBuildFlags::PreferFastTrace);

    for (const auto& part : model.parts) {
        if (part.count == 0) {
            continue;
        }

        auto triangles = nvrhi::rt::GeometryTriangles()
                             .setVertexBuffer(shape.vertices)
                             .setVertexFormat(nvrhi::Format::RGB32_FLOAT)
                             .setVertexOffset(offsetof(Vertex, position))
                             .setVertexStride(sizeof(Vertex))
                             .setVertexCount(uint32_t(model.vertices.size()))
                             .setIndexBuffer(shape.indices)
                             .setIndexFormat(nvrhi::Format::R32_UINT)
                             .setIndexOffset(uint64_t(part.first) * sizeof(uint32_t))
                             .setIndexCount(part.count);
        // Opaque, so that the card settles every hit itself.
        nvrhi::rt::GeometryDesc geometry;
        geometry.setTriangles(triangles).setFlags(nvrhi::rt::GeometryFlags::Opaque);
        description.addBottomLevelGeometry(geometry);
    }

    auto made = device.createAccelStruct(description);
    if (!backed(device, made)) {
        return nullptr;
    }

    const auto& geometries = description.bottomLevelGeometries;
    auto flags = description.buildFlags;
    commands.buildBottomLevelAccelStruct(made, geometries.data(), geometries.size(), flags);
    return made;
}


bool gather(nvrhi::IDevice& device,
            nvrhi::ICommandList& commands, // open, and left open
            Scene& scene, const Instances& placed) {
    if (placed.size() > scene.rayCapacity) {
        nvrhi::rt::AccelStructDesc description;
        description.setTopLevelMaxInstances(placed.size()).setDebugName("rays");
        auto made = device.createAccelStruct(description);
        if (!backed(device, made)) {
            return false;
        }

        scene.rays = made;
        scene.rayCapacity = placed.size();
    }

    commands.buildTopLevelAccelStruct(scene.rays, placed.data(), placed.size());
    return true;
}

} // namespace orrery::render
