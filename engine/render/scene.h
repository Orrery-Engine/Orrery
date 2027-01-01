// What the renderer holds of a world: which objects have a model and where they are, each of those
// models' meshes on the card, and the suns.
#pragma once

#include "asset/models.h"
#include "core/error.h"
#include "core/id.h"
#include "core/maths.h"
#include "render/eye.h"
#include "render/pipeline.h"
#include "world/overlay.h"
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
    float axes[3][4];
    uint32_t first;
};


// light.slang's push constants.
struct LightPush {
    float projection[4];
    float axes[3][4];
    float blank[4];
    float size[2];
    float exposure;
    uint32_t suns;
};


// overlay.slang's push constants for strokes. offset is the lens's third number, which a depth has
// taken off it.
struct OverlayPush {
    float size[2];
    float offset;
};


// mark.slang's push constants. first is where the model's objects start among the instances.
struct MarkPush {
    float projection[4];
    uint32_t first;
};


// The camera as the passes need it. projection scales across and up, and its last two numbers give
// the depth.
struct Lens {
    Vec3 axes[3]; // right, up and back
    Vec3 position;
    float projection[4];
};

// The lens that draws this view into a picture of this size.
Lens lens(const View& view, int width, int height);


// Where an object is for the card: the model to the camera's own axes, a row for each. It's worked
// out from the camera in doubles and made floats last, so that an object far from the origin draws
// as cleanly as one beside it.
void rows(const Mat4& pose, const Lens& camera, float view[3][4]);


// A sun as the world has it. toward is the way to it, and lux is red, green and blue.
struct Sun {
    Vec3 toward, lux;
};


// An object with a model, its pose in the world, and what it's under, empty at the top.
struct Placed {
    Id model;
    Mat4 pose;
    Id parent;
};


// One model's mesh on the card.
struct Shape {
    const Model* from = nullptr;           // what was copied to the card
    nvrhi::BufferHandle vertices, indices; // neither when there's nothing to draw
    nvrhi::rt::AccelStructHandle traced;   // the same mesh as rays search it
    std::vector<Part> parts;
    std::vector<Surface> surfaces;
    Box box; // round the whole mesh, in the model's own axes
};


struct Scene {
    Models& models; // has to outlive this

    // Which model an object draws is written here and nowhere else, so nothing can disagree with
    // it. A shape is there for each model some object draws.
    std::map<Id, Placed> objects; // by the object's ID
    std::map<Id, Shape> shapes;   // by the model's ID
    std::map<Id, Sun> suns;       // by the object's ID

    // What each object with no mesh is under, for those that are under something. With the parents
    // in objects, it's the way up from anything that's drawn, for an outline to walk.
    std::map<Id, Id> bare;

    // Where each object of a frame is, which every draw writes again. It grows when there are more
    // objects, and bound is made again with it.
    nvrhi::BufferHandle instances;
    nvrhi::BindingSetHandle bound;
    size_t capacity = 0;

    // What a lit frame's rays search and the suns they go toward, both written again by every lit
    // draw. Each grows as instances does.
    nvrhi::rt::AccelStructHandle rays;
    size_t rayCapacity = 0;
    nvrhi::BufferHandle beams;
    size_t beamCapacity = 0;

    // A frame's strokes as the card reads them, which every draw with any writes again. It grows as
    // instances does.
    nvrhi::BufferHandle segments;
    size_t segmentCapacity = 0;

    // A frame's outlined objects and each outline's colour, written and grown the same way.
    nvrhi::BufferHandle marked, inks;
    size_t markedCapacity = 0;
    size_t inkCapacity = 0;

    // Reads every object with a model or a sun out of the world, in place of all that was held.
    void refresh(nvrhi::IDevice& device, nvrhi::ICommandList& commands, const World& world);

    // Reads these objects and everything under them again. One that has gone is taken out.
    void changed(nvrhi::IDevice& device,
                 nvrhi::ICommandList& commands, // open, and left open
                 const World& world, std::span<const Id> ids);

    // Reads one object's mesh, in place of what was held for it. Gives back the model it has
    // stopped drawing, empty when there's none.
    Id read(const World& world, Id object);

    // Reads one object's sun, in place of what was held for it.
    void shine(const World& world, Id object);

    // Lets go of each of these models' shapes that no object draws now, and copies to the card each
    // model that's in and isn't there yet.
    void settle(nvrhi::IDevice& device, nvrhi::ICommandList& commands, const std::set<Id>& left);
};


// Where each object is, as the rays' list takes it.
using Instances = std::vector<nvrhi::rt::InstanceDesc>;


// Draws every mesh of the scene into the eye's surface buffers, as the view sees it. Gives back
// where each one was drawn, in the camera's axes, for rays to be traced against. notFound with path
// gpu when the card can't make room for the objects.
Result<Instances> surfaces(nvrhi::IDevice& device,
                           nvrhi::ICommandList& commands, // open, and left open
                           Scene& scene,                  // what to draw
                           const Pipelines::Made& pipeline, Buffers& eye, const View& view);


// Lights the surfaces just drawn into the eye's picture, with a shadow where a sun can't be seen.
// placed is what surfaces gave back, and mustn't be empty. notFound with path gpu when the card
// can't make room.
Result<Ok> light(nvrhi::IDevice& device,
                 nvrhi::ICommandList& commands,                 // open, and left open
                 Scene& scene,                                  // for its suns
                 const Pipelines::Made& pipeline, Buffers& eye, // lit into its picture
                 const View& view, const Instances& placed);


// Draws the strokes over the eye's picture, each tested against the depth the surfaces left.
// notFound with path gpu when the card can't make room.
Result<Ok> strokes(nvrhi::IDevice& device,
                   nvrhi::ICommandList& commands,                 // open, and left open
                   Scene& scene,                                  // for its buffer of strokes
                   const Pipelines::Made& pipeline, Buffers& eye, // drawn over its picture
                   const View& view, std::span<const Overlay::Stroke> drawn);


// Draws a line round each outlined object's shape over the eye's picture, with everything under the
// object as part of its shape. notFound with path gpu when the card can't make room.
Result<Ok> outlines(nvrhi::IDevice& device,
                    nvrhi::ICommandList& commands, // open, and left open
                    Scene& scene,                  // what the outlined objects are in
                    const Pipelines::Made& mark,   // draws their shapes
                    const Pipelines::Made& line,   // and then the lines round them
                    Buffers& eye, const View& view, std::span<const Overlay::Outline> wanted);

} // namespace orrery::render
