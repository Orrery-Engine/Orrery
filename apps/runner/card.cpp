// Opens a runner's graphics card, and hands its renderer the world.

#include "card.h"

#include "core/platform.h"
#include "describe/builtin.h"

namespace orrery::runner {

Result<Ok> Card::open(const Project& project, const Migrations& migrations) {
    auto folder = platform::cache();
    if (!folder.ok()) {
        return folder.error();
    }

    cache.emplace(folder.value());
    models.emplace(project, migrations, *cache);

    auto opened = render::Renderer::open(*models, *cache);
    if (!opened.ok()) {
        return opened.error();
    }

    renderer = std::move(opened.value());
    return Ok{};
}


void Card::refresh(const World& world) {
    // Waited for each time, as a linked run can be given a new model on the way. One that won't
    // import is no reason to stop: it's drawn as a box and listed in faults.
    for (Id object : world.holding<Mesh>()) {
        if (const Id model = world.read<Mesh>(object)->model) {
            models->wait(model);
        }
    }

    // The renderer draws what was last refreshed.
    renderer->refresh(world);
}

} // namespace orrery::runner
