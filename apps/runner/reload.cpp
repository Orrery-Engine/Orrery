// Draws a frame when a shader has been saved, and says how long that took.

#include "reload.h"

#include "capture.h"

#include "core/json.h"

#include <format>

namespace orrery::runner {

// In s, from one look for saved shaders to the next.
constexpr double pause = 0.25;


// Text as JSON writes it, without the newline that write ends on, so that a line stays one line.
static std::string quoted(const std::string& text) {
    auto written = write(Json(text));
    written.pop_back();
    return written;
}


Result<std::optional<std::string>> Reload::look(const World& world) {
    const double now = platform::now();
    if (now < due) {
        return std::optional<std::string>();
    }
    due = now + pause;

    // Looked up each time, as a linked run's camera can be deleted, and before the card is opened.
    auto seen = through(world, camera);
    if (!seen.ok()) {
        return seen.error();
    }

    if (!card.renderer) {
        auto opened = card.open(project, migrations);
        if (!opened.ok()) {
            return opened.error();
        }

        eye = card.renderer->eye(size.width, size.height);
        if (!eye) {
            const char* advice = "The graphics card couldn't make the picture. Restart the "
                                 "program, or update its driver.";
            return Error{"notFound", "gpu", advice, "", ""};
        }

        // So that the models are in as well, and the first shader saved is timed like the rest.
        card.refresh(world);
        return std::optional<std::string>(R"({"reload": "ready"})");
    }

    const double asked = platform::now();
    auto changed = card.renderer->reload();
    if (!changed.ok()) {
        const Error& error = changed.error();
        // A card that's gone ends the run. A broken shader is told of, and the run goes on.
        if (error.path == "gpu") {
            return error;
        }

        return std::optional(std::format(R"({{"reload": false, "code": {}, "path": {}, "detail": {}}})", quoted(error.code),
                                         quoted(error.path), quoted(error.detail)));
    }
    if (!changed.value()) {
        return std::optional<std::string>();
    }

    // In the time as well, since the frame can't be drawn without it.
    card.refresh(world);

    auto drawn = card.renderer->draw(*eye, seen.value());
    if (!drawn.ok()) {
        return drawn.error();
    }

    // draw only hands the work over, and reading the picture back waits for the card to finish it.
    auto picture = card.renderer->read(*eye);
    if (!picture.ok()) {
        return picture.error();
    }

    const double ms = (platform::now() - asked) * 1000;
    return std::optional(std::format(R"({{"reload": true, "ms": {:.3f}}})", ms));
}

} // namespace orrery::runner
