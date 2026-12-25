// What a click in the view lands on, and how big an object is so the view can frame it.
#pragma once

#include "asset/model.h"
#include "asset/models.h"
#include "core/id.h"
#include "core/maths.h"
#include "world/world.h"

#include <optional>

namespace orrery::editor {

// The object the ray meets first, or nothing. Of two met at the same distance it's the lower ID.
// A mesh that names a model is met by its triangles, and everything else by a ball 0.25 m across
// at its origin. It never waits for a model. An object whose model is still importing can't be
// picked, and for now neither can one whose model failed to import.
std::optional<Id> pick(const World& world, Models& models, const Ray& ray);

// The box in the world round the object and everything under it. An object with no model to use,
// importing and failed ones included, counts as its ball. Throws for an ID that isn't in the
// world, as pose does, so ask World::has first.
Box bounds(const World& world, Models& models, Id object);

// How far along the ray it meets the model standing at this pose, or nothing.
std::optional<double> met(const Model& model, const Mat4& pose, const Ray& ray);

} // namespace orrery::editor
