#include "describe/builtin.h"

namespace orrery {

void builtin(Schema& schema) {
    auto rotation = field("rotation", &Transform::rotation);
    rotation.kind = Field::Kind::quat;
    schema.add<Transform>("transform", "", {field("position", &Transform::position), rotation, field("scale", &Transform::scale)});

    auto colour = field("colour", &Light::colour);
    colour.kind = Field::Kind::colour;
    auto kind = field("kind", &Light::kind);
    kind.kind = Field::Kind::choice;
    kind.choices = {"point", "spot", "sun"};
    auto lumens = field("lumens", &Light::lumens);
    lumens.least = 0;
    schema.add<Light>("light", "", {colour, kind, lumens});
}

} // namespace orrery
