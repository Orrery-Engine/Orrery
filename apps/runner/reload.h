// A run's reload: shaders that somebody saves are drawn again while the game goes on.

#pragma once

#include "card.h"

#include "core/error.h"
#include "core/platform.h"
#include "project/project.h"
#include "render/renderer.h"
#include "world/world.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace orrery::runner {

// Nothing of the graphics card is made until the first look. The project and the migrations have
// to outlive this.
class Reload {
public:
    Reload(std::string camera, platform::Sides size, const Project& project, const Migrations& migrations)
        : camera(std::move(camera)), size(size), project(project), migrations(migrations) {}

    // Looks for saved shaders when a look is due, and gives back the line to print when there's
    // one: that it's ready, once, then each frame's time, or why a shader wouldn't compile. A shader
    // saved ahead of ready may be drawn with from the start and have no line.
    Result<std::optional<std::string>> look(const World& world);

private:
    std::string camera; // a name or an ID
    platform::Sides size;
    const Project& project;
    const Migrations& migrations;
    double due = 0; // on platform::now's clock

    // The eye has to go before the renderer that made it.
    Card card;
    std::unique_ptr<render::Eye> eye;
};

} // namespace orrery::runner
