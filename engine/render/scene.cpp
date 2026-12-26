// Reads a world's meshes and suns, all of them or those that changed, and copies their models to
// the card.
#include "render/scene.h"

#include "describe/builtin.h"
#include "render/trace.h"
#include "world/pose.h"

#include <utility>

namespace orrery::render {

// The place of "sun" in the kinds of light that builtin.cpp lists.
constexpr int sunKind = 2;


// What's drawn for a model that won't import: a box from -0.5 to 0.5 on each axis, coloured to be
// noticed. halfSide in editor/pick.cpp has to match it, or a click misses what's on screen.
static Model standIn() {
    Model model;
    for (int axis = 0; axis < 3; axis++) {
        for (float side : {-1.0f, 1.0f}) {
            // Each face has corners of its own, so that its normal is its own.
            auto first = uint32_t(model.vertices.size());
            for (auto [across, up] : {std::pair(-1, -1), {1, -1}, {1, 1}, {-1, 1}}) {
                Vertex corner{};
                corner.position[axis] = 0.5f * side;
                corner.position[(axis + 1) % 3] = 0.5f * side * across;
                corner.position[(axis + 2) % 3] = 0.5f * up;
                corner.normal[axis] = side;
                model.vertices.push_back(corner);
            }

            for (uint32_t index : {0, 1, 2, 0, 2, 3}) {
                model.indices.push_back(first + index);
            }
        }
    }

    Surface warning;
    warning.colour[1] = 0;
    model.surfaces = {warning};
    model.parts = {{0, uint32_t(model.indices.size()), 0}};
    model.box = {{-0.5, -0.5, -0.5}, {0.5, 0.5, 0.5}};

    return model;
}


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
    shape.traced = nullptr;
    shape.parts = model.parts;
    shape.surfaces = model.surfaces;
    shape.box = model.box;

    // The card refuses a buffer with no size.
    if (model.vertices.empty() || model.indices.empty() || model.parts.empty()) {
        return;
    }

    auto vertices = nvrhi::BufferDesc().setIsVertexBuffer(true).setDebugName("vertices");
    vertices.setInitialState(nvrhi::ResourceStates::VertexBuffer).setIsAccelStructBuildInput(true);
    size_t size = model.vertices.size() * sizeof(Vertex);
    shape.vertices = filled(device, commands, vertices, model.vertices.data(), size);

    auto indices = nvrhi::BufferDesc().setIsIndexBuffer(true).setDebugName("indices");
    indices.setInitialState(nvrhi::ResourceStates::IndexBuffer).setIsAccelStructBuildInput(true);
    size = model.indices.size() * sizeof(uint32_t);
    shape.indices = filled(device, commands, indices, model.indices.data(), size);

    if (shape.vertices && shape.indices) {
        shape.traced = structure(device, commands, model, shape);
    }

    // Tried again at the next refresh.
    if (!shape.traced) {
        shape.vertices = nullptr;
        shape.indices = nullptr;
        shape.from = nullptr;
    }
}


Id Scene::read(const World& world, Id object) {
    Id before;
    if (auto held = objects.find(object); held != objects.end()) {
        before = held->second.model;
        objects.erase(held);
    }
    bare.erase(object);

    const Mesh* mesh = world.has(object) ? world.read<Mesh>(object) : nullptr;
    Id after = mesh ? mesh->model : Id{};
    if (after) {
        objects.emplace(object, Placed{after, pose(world, object), world.parent(object)});
        shapes.try_emplace(after);
    } else if (world.has(object)) {
        if (Id parent = world.parent(object)) {
            bare.emplace(object, parent);
        }
    }

    return before == after ? Id{} : before;
}


void Scene::shine(const World& world, Id object) {
    suns.erase(object);
    const Light* light = world.read<Light>(object);
    if (light && light->kind == sunKind) {
        // A light shines along its own -Z, so the way to it is where its Z goes.
        Mat4 placed = pose(world, object);
        Vec3 toward = unit(Vec3{placed.cell[8], placed.cell[9], placed.cell[10]});
        Vec3 colour{light->colour[0], light->colour[1], light->colour[2]};
        suns[object] = {toward, colour * light->lux};
    }
}


void Scene::settle(nvrhi::IDevice& device,
                   nvrhi::ICommandList& commands, // open, and left open
                   const std::set<Id>& left) {
    // A shape kept with no object would hold its buffers for good. Letting go of them is safe
    // while the card draws, as NVRHI's command lists hold what they use until it has finished.
    std::set<Id> unused = left;
    for (auto each = objects.begin(); each != objects.end() && !unused.empty(); ++each) {
        unused.erase(each->second.model);
    }
    for (Id asset : unused) {
        shapes.erase(asset);
    }

    // Each model is asked for once, however many objects draw it. A replaced one comes back as
    // another pointer. With none and no fault it's still importing, and draws nothing yet.
    static const Model broken = standIn();
    for (auto& [asset, shape] : shapes) {
        const Model* model = models.find(asset);
        if (!model && models.fault(asset)) {
            model = &broken;
        }

        if (model && model != shape.from) {
            upload(device, commands, shape, *model);
        }
    }
}


void Scene::refresh(nvrhi::IDevice& device, nvrhi::ICommandList& commands, const World& world) {
    std::set<Id> held;
    for (const auto& [asset, shape] : shapes) {
        held.insert(asset);
    }

    objects.clear();
    bare.clear();
    suns.clear();
    for (Id object : world.all()) {
        read(world, object);
    }
    for (Id object : world.holding<Light>()) {
        shine(world, object);
    }

    settle(device, commands, held);
}


void Scene::changed(nvrhi::IDevice& device,
                    nvrhi::ICommandList& commands, // open, and left open
                    const World& world, std::span<const Id> ids) {
    std::set<Id> left;
    std::vector<Id> waiting(ids.begin(), ids.end());

    // What's under an object moves with it, so each one's children wait their turn too.
    while (!waiting.empty()) {
        Id object = waiting.back();
        waiting.pop_back();
        if (Id dropped = read(world, object)) {
            left.insert(dropped);
        }
        shine(world, object);

        if (world.has(object)) {
            auto below = world.children(object);
            waiting.insert(waiting.end(), below.begin(), below.end());
        }
    }

    settle(device, commands, left);
}

} // namespace orrery::render
