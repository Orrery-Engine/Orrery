// What the renderer holds of a world: which objects have a model and where they are, and each of
// those models' meshes on the card.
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
#include <set>
#include <span>
#include <vector>

namespace orrery::render {

// surface.slang's push constants. first is where the model's objects start among the instances.
struct SurfacePush {
    float colour[4];
    float projection[4];
    uint32_t first;
};


// An object with a model, and its pose in the world.
struct Placed {
    Id model;
    Mat4 pose;
};


// One model's mesh on the card.
struct Shape {
    const Model* from = nullptr;           // what was copied to the card
    nvrhi::BufferHandle vertices, indices; // neither when there's nothing to draw
    std::vector<Part> parts;
    std::vector<Surface> surfaces;
};


struct Scene {
    Models& models; // has to outlive this

    // Which model an object draws is written here and nowhere else, so nothing can disagree with
    // it. A shape is there for each model some object draws.
    std::map<Id, Placed> objects; // by the object's ID
    std::map<Id, Shape> shapes;   // by the model's ID

    // Where each object of a frame is, which every draw writes again. It grows when there are more
    // objects, and bound is made again with it.
    nvrhi::BufferHandle instances;
    nvrhi::BindingSetHandle bound;
    size_t capacity = 0;

    // Reads every object with a model out of the world, in place of all that was held.
    void refresh(nvrhi::IDevice& device, nvrhi::ICommandList& commands, const World& world);

    // Reads these objects and everything under them again. One that has gone is taken out.
    void changed(nvrhi::IDevice& device,
                 nvrhi::ICommandList& commands, // open, and left open
                 const World& world, std::span<const Id> ids);

    // Reads one object, in place of what was held for it. Gives back the model it has stopped
    // drawing, empty when there's none.
    Id read(const World& world, Id object);

    // Lets go of each of these models' shapes that no object draws now, and copies to the card each
    // model that's in and isn't there yet.
    void settle(nvrhi::IDevice& device, nvrhi::ICommandList& commands, const std::set<Id>& left);
};


// Draws every mesh of the scene into the eye's surface buffers, as the view sees it. notFound with
// path gpu when the card can't make room for the objects.
Result<Ok> surfaces(nvrhi::IDevice& device,
                    nvrhi::ICommandList& commands, // open, and left open
                    Scene& scene,                  // what to draw
                    const Pipelines::Made& pipeline, Buffers& eye, const View& view);

} // namespace orrery::render
