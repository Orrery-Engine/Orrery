#include "sim/sample.h"

#include "describe/builtin.h"

#include <cmath>
#include <string>

namespace orrery {

struct Velocity {
    double linear[3]{0, 0, 0}; // per second
};

struct Wander {
    double speed = 1;
    double bound = 10; // how far from the origin it goes before it says so
    std::string steer = "moveX";
    // Whether wander.left has been said. It isn't described as a field, so it goes away with the component and no file or
    // hash holds it.
    bool left = false;
};

static void move(Sim& sim) {
    auto& world = sim.world();
    for (auto id : world.all()) {
        auto velocity = world.edit<Velocity>(id);
        auto transform = world.edit<Transform>(id);
        if (!velocity || !transform) continue;
        for (int axis = 0; axis < 3; axis++) transform->position[axis] += velocity->linear[axis] * sim.seconds();
    }
}

static void wander(Sim& sim) {
    auto& world = sim.world();
    // In ID order, so that each wanderer draws the same number on every run.
    for (auto id : world.all()) {
        auto wanderer = world.edit<Wander>(id);
        auto velocity = world.edit<Velocity>(id);
        auto transform = world.edit<Transform>(id);
        if (!wanderer || !velocity || !transform) continue;

        const auto& position = transform->position;
        auto distance = std::sqrt(position[0] * position[0] + position[1] * position[1] + position[2] * position[2]);
        if (!wanderer->left && distance > wanderer->bound) {
            wanderer->left = true;
            sim.emit("wander.left", id, Json::Map());
        }
        velocity->linear[0] += wanderer->speed * (sim.random().unit() - 0.5 + sim.held(wanderer->steer));
    }
}

void sample(Schema& schema, Sim& sim) {
    schema.add<Velocity>("velocity", "", {field("linear", &Velocity::linear)});
    schema.add<Wander>("wander", "", {field("bound", &Wander::bound), field("speed", &Wander::speed), field("steer", &Wander::steer)});

    // An object moves first, so its distance is checked on the tick it moved.
    sim.add("velocity", move);
    sim.add("wander", wander);
}

} // namespace orrery
