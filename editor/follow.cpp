// Reading another maker's camera, or looking at what they touched.
#include "editor/follow.h"

namespace orrery::editor {

// Where a view following this maker heads for.
std::optional<Orbit> followed(const Sighting& maker, const Orbit& mine, const std::optional<Box>& newest, double angle) {
    if (!maker.camera.isNull()) {
        // The hub has checked that these are numbers and nothing about their size, and their own
        // angle has nowhere to go in an orbit.
        const Json& camera = maker.camera;
        const Json& centre = camera["centre"];

        Orbit theirs{
            {centre[0].asNumber(), centre[1].asNumber(), centre[2].asNumber()},
            camera["distance"].asNumber(),
            camera["turn"].asNumber(),
            camera["tilt"].asNumber(),
        };

        return limited(theirs);
    }

    if (newest) {
        return framed(mine, *newest, angle);
    }

    return std::nullopt;
}

} // namespace orrery::editor
