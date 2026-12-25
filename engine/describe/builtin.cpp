#include "describe/builtin.h"

namespace orrery {

// A field with the unit it's shown in and the limits its numbers keep to. Gives back the field.
static Field measured(Field entry, std::string unit, std::optional<double> least = {}, std::optional<double> most = {}) {
    entry.unit = std::move(unit);
    entry.least = least;
    entry.most = most;
    return entry;
}


void builtin(Schema& schema) {
    schema.add<Transform>("transform", "",
                          {
                              measured(field("position", &Transform::position), "m"),
                              measured(quat("rotation", &Transform::rotation), "degrees"), // shown as three angles
                              field("scale", &Transform::scale),
                          });

    schema.add<Light>("light", "",
                      {
                          colour("colour", &Light::colour),
                          choice("kind", &Light::kind, {"point", "spot", "sun"}),
                          measured(field("lumens", &Light::lumens), "lm", 0),
                          measured(field("cone", &Light::cone), "degrees", 1, 179),
                          measured(field("lux", &Light::lux), "lux", 0),
                      });

    schema.add<Camera>("camera", "",
                       {
                           measured(field("angle", &Camera::angle), "degrees", 1, 179),
                           measured(field("nearest", &Camera::nearest), "m", 0.001),
                           measured(field("farthest", &Camera::farthest), "m", 0.01),
                           measured(field("exposure", &Camera::exposure), "EV", -10, 24),
                       });

    schema.add<Mesh>("mesh", "", {asset("model", &Mesh::model)});
}

} // namespace orrery
