#include "describe/builtin.h"

namespace orrery {

void builtin(Schema& schema) {
    schema.add<Transform>(
        "transform", "",
        {field("position", &Transform::position), quat("rotation", &Transform::rotation), field("scale", &Transform::scale)});

    auto lumens = field("lumens", &Light::lumens);
    lumens.least = 0;
    schema.add<Light>("light", "", {colour("colour", &Light::colour), choice("kind", &Light::kind, {"point", "spot", "sun"}), lumens});
}

} // namespace orrery
