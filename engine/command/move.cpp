// What object.move changes in an object's transform.

#include "command/move.h"

#include "command/command.h"
#include "describe/builtin.h"
#include "world/pose.h"

#include <algorithm>
#include <cmath>

namespace orrery {

// Numbers this close are the same number with the rounding of working through a parent on it.
constexpr double rounding = 1e-9;


// Whether two runs of numbers differ by no more than rounding.
static bool same(const double* left, const double* right, int count) {
    for (int each = 0; each < count; each++) {
        if (std::abs(left[each] - right[each]) > rounding) {
            return false;
        }
    }

    return true;
}


// Whether two saved rotations are one rotation. All four signs can be turned round, and the length
// needn't be 1.
static bool sameTurn(const double (&left)[4], const double (&right)[4]) {
    const Quat first = unit(Quat{left[0], left[1], left[2], left[3]});
    const Quat second = unit(Quat{right[0], right[1], right[2], right[3]});
    const double along = first.x * second.x + first.y * second.y + first.z * second.z + first.w * second.w;
    const double side = along < 0 ? -1 : 1;

    const double one[]{first.x, first.y, first.z, first.w};
    const double other[]{side * second.x, side * second.y, side * second.z, side * second.w};

    return same(one, other, 4);
}


// The parts that have to change for the object to stand where it does under another parent.
static Result<Json::Map> keeping(const World& world, Id id, Id parent) {
    const Transform* held = world.read<Transform>(id);
    if (!held) {
        return Json::Map();
    }

    const Transform wanted = under(world, parent, pose(world, id));

    // A parent with a tiny scale can ask for numbers past what a double holds, and no file takes one.
    auto finite = [](double each) { return std::isfinite(each); };
    if (!std::ranges::all_of(wanted.position, finite) || !std::ranges::all_of(wanted.scale, finite)) {
        return Error{"range", "parent", "Staying put under that object takes numbers too big to hold. Give it a bigger scale.", "",
                     parent.text()};
    }

    // Rotation and scale are asked about together first. under() writes a mirror or a scale of 0
    // another way, though the object is turned and stretched as it was.
    const Mat4 before = local(*held);
    const Mat4 after = local(wanted);
    const bool shaped = same(before.cell, after.cell, 12); // the three columns before the origin

    const Component* transform = world.schema.find("transform");
    Json::Map parts;

    if (!same(held->position, wanted.position, 3)) {
        parts["position"] = transform->field("position")->read(&wanted);
    }

    if (!shaped && !sameTurn(held->rotation, wanted.rotation)) {
        parts["rotation"] = transform->field("rotation")->read(&wanted);
    }

    if (!shaped && !same(held->scale, wanted.scale, 3)) {
        parts["scale"] = transform->field("scale")->read(&wanted);
    }

    return parts;
}


// The given parts that differ from what the object has, each checked as object.set checks it.
static Result<Json::Map> differing(const World& world, Id id, const Json& given) {
    if (!given.isMap()) {
        return Error{"mismatch", "transform", "That isn't the kind of value that goes here.",
                     "a map with any of position, rotation and scale", ""};
    }

    const Component* transform = world.schema.find("transform");
    Json::Map parts;

    for (const auto& [name, value] : given.asMap()) {
        const auto path = "transform." + name;
        const Field* field = transform ? transform->field(name) : nullptr;
        if (!field) {
            return unknownPath(path);
        }

        auto checked = accept(field, path, value);
        if (!checked.ok()) {
            return checked.error();
        }

        auto held = world.get(id, "transform", name);
        if (!held.ok()) {
            return held.error();
        }

        if (checked.value() != held.value()) {
            parts[name] = std::move(checked.value());
        }
    }

    return parts;
}


Result<Json::Map> movedParts(const World& world, const Json& params) {
    auto id = existing(world, params, "id");
    if (!id.ok()) {
        return id.error();
    }

    if (auto refused = refuseInner(world, id.value(), "parent")) {
        return *refused;
    }

    // Null is the top, so leaving it out has to be told apart.
    if (!params.has("parent")) {
        return Error{"invalid", "parent", "A param is missing or isn't what goes there.", "an object's ID, or null for the top", ""};
    }

    auto given = accept(nullptr, "parent", params["parent"]);
    if (!given.ok()) {
        return given.error();
    }

    // Null has no text, and no text parses to the empty ID, which is the top.
    const Id parent = given.value().isNull() ? Id{} : Id::parse(given.value().asText()).value();
    if (auto refused = refuseParent(world, parent)) {
        return *refused;
    }

    if (params.has("transform")) {
        return differing(world, id.value(), params["transform"]);
    }

    // There's no pose to ask of a parent that isn't here, and World::reparent refuses it.
    if (parent && !world.has(parent)) {
        return Json::Map();
    }

    return keeping(world, id.value(), parent);
}

} // namespace orrery
