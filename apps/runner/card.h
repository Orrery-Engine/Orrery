// The graphics card as a runner opens it, for its captures or for a reload.

#pragma once

#include "asset/cache.h"
#include "asset/models.h"
#include "core/error.h"
#include "project/project.h"
#include "render/renderer.h"
#include "world/world.h"

#include <memory>
#include <optional>

namespace orrery::runner {

// Nothing of it is made until open. The project and the migrations have to outlive it.
struct Card {
    // In this order, as each uses the ones above it.
    std::optional<Cache> cache;
    std::optional<Models> models;
    std::unique_ptr<render::Renderer> renderer;

    // Opens the cache, the models and the card.
    Result<Ok> open(const Project& project, const Migrations& migrations);

    // Gives the renderer the world as it is now, with every model it names in.
    void refresh(const World& world);
};

} // namespace orrery::runner
