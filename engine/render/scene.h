// What the renderer holds of a world: which objects have a mesh and where they are, and each
// model's mesh on the card.
#pragma once

#include "asset/models.h"
#include "core/error.h"
#include "core/id.h"
#include "core/maths.h"
#include "render/eye.h"
#include "render/pipeline.h"
#include "world/view.h"
#include "world/world.h"

#include <nvrhi/nvrhi.h>

#include <map>
#include <utility>
#include <vector>

namespace orrery::render {

// surface.slang's push constants. first is where the model's objects start among the instances.
struct SurfacePush {
    float colour[4];
    float projection[4];
    uint32_t first;
};


// One model's mesh on the card, with the objects that draw it.
struct Shape {
    const Model* from = nullptr;           // what was copied to the card
    nvrhi::BufferHandle vertices, indices; // neither when there's nothing to draw
    std::vector<Part> parts;
    std::vector<Surface> surfaces;
    std::vector<std::pair<Id, Mat4>> objects; // each with its pose in the world
};


struct Scene {
    Models& models;             // has to outlive this
    std::map<Id, Shape> shapes; // by the model's ID

    // Where each object of a frame is, which every draw writes again. It grows when there are more
    // objects, and bound is made again with it.
    nvrhi::BufferHandle instances;
    nvrhi::BindingSetHandle bound;
    size_t capacity = 0;

    // Reads every object with a mesh out of the world, and copies to the card each model that's in
    // and isn't there yet.
    void refresh(nvrhi::IDevice& device, nvrhi::ICommandList& commands, const World& world);
};


// Draws every mesh of the scene into the eye's surface buffers, as the view sees it. notFound with
// path gpu when the card can't make room for the objects.
Result<Ok> surfaces(nvrhi::IDevice& device,
                    nvrhi::ICommandList& commands, // open, and left open
                    Scene& scene,                  // what to draw
                    const Pipelines::Made& pipeline, Buffers& eye, const View& view);

} // namespace orrery::render
