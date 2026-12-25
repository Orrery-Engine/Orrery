// Reads a world's meshes and copies their models to the card.
#include "render/scene.h"

#include "describe/builtin.h"
#include "world/pose.h"

namespace orrery::render {

// A buffer on the card holding these bytes, or nothing when the card can't make it.
static nvrhi::BufferHandle filled(nvrhi::IDevice& device,
                                  nvrhi::ICommandList& commands, // open, and left open
                                  nvrhi::BufferDesc description, const void* bytes, size_t size) {
    description.setByteSize(size).setKeepInitialState(true);

    auto buffer = device.createBuffer(description);
    if (buffer) {
        commands.writeBuffer(buffer, bytes, size);
    }

    return buffer;
}


// Copies a model's mesh to the card in place of whatever the shape held. The model's pointer is
// only good until it's asked for again, so everything a draw needs is copied now.
static void upload(nvrhi::IDevice& device,
                   nvrhi::ICommandList& commands, // open, and left open
                   Shape& shape,                  // made again
                   const Model& model) {
    shape.from = &model;
    shape.vertices = nullptr;
    shape.indices = nullptr;
    shape.parts = model.parts;
    shape.surfaces = model.surfaces;

    // The card refuses a buffer with no size.
    if (model.vertices.empty() || model.indices.empty() || model.parts.empty()) {
        return;
    }

    auto vertices = nvrhi::BufferDesc().setIsVertexBuffer(true).setDebugName("vertices");
    vertices.setInitialState(nvrhi::ResourceStates::VertexBuffer);
    size_t size = model.vertices.size() * sizeof(Vertex);
    shape.vertices = filled(device, commands, vertices, model.vertices.data(), size);

    auto indices = nvrhi::BufferDesc().setIsIndexBuffer(true).setDebugName("indices");
    indices.setInitialState(nvrhi::ResourceStates::IndexBuffer);
    size = model.indices.size() * sizeof(uint32_t);
    shape.indices = filled(device, commands, indices, model.indices.data(), size);

    // Tried again at the next refresh.
    if (!shape.vertices || !shape.indices) {
        shape.vertices = nullptr;
        shape.indices = nullptr;
        shape.from = nullptr;
    }
}


void Scene::refresh(nvrhi::IDevice& device, nvrhi::ICommandList& commands, const World& world) {
    for (auto& [asset, shape] : shapes) {
        shape.objects.clear();
    }

    for (Id object : world.all()) {
        const Mesh* mesh = world.read<Mesh>(object);
        if (mesh && mesh->model) {
            shapes[mesh->model].objects.push_back({object, pose(world, object)});
        }
    }

    // Each model is asked for once, however many objects draw it. A replaced one comes back as
    // another pointer.
    for (auto& [asset, shape] : shapes) {
        if (shape.objects.empty()) {
            continue;
        }

        const Model* model = models.find(asset);
        if (model && model != shape.from) {
            upload(device, commands, shape, *model);
        }
    }
}

} // namespace orrery::render
