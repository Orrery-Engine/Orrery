// The ray tracing structures that shadow rays search: one for each model's mesh, and the list of
// where each of them sits.
#pragma once

#include "render/scene.h"

#include <nvrhi/nvrhi.h>


namespace orrery::render {

// Makes and builds the structure for a model whose mesh is in the shape's buffers. Nothing when the
// card can't make it.
nvrhi::rt::AccelStructHandle structure(nvrhi::IDevice& device,
                                       nvrhi::ICommandList& commands, // open, and left open
                                       const Model& model, const Shape& shape);


// Builds scene.rays again from where each structure sits, which mustn't be empty. false when the
// card can't make room for them.
bool gather(nvrhi::IDevice& device,
            nvrhi::ICommandList& commands, // open, and left open
            Scene& scene, const Instances& placed);

} // namespace orrery::render
