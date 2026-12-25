// What the inspector shows for one object, and what could be added to it.
#include "editor/fields.h"

#include "core/maths.h"
#include "editor/letters.h"

#include <algorithm>
#include <cmath>

namespace orrery::editor {

// How far apart the four numbers of two rotations of length 1 can be and still count as one
// rotation. Angles typed back give numbers within about 1e-15 of the ones they were read from.
constexpr double sameRotation = 1e-9;


// The field's name for a person, so that openAngle reads Open angle.
static std::string label(std::string_view name) {
    std::string words;

    for (char letter : name) {
        if (letter >= 'A' && letter <= 'Z' && !words.empty()) {
            words += ' ';
            words += lowered(std::string_view(&letter, 1));
        } else {
            words += letter;
        }
    }

    if (!words.empty() && words[0] >= 'a' && words[0] <= 'z') {
        words[0] = static_cast<char>(words[0] - 'a' + 'A');
    }

    return words;
}


// The rotation a quat field's value holds.
static Quat quaternion(const Json& value) {
    const Json::List& numbers = value.asList();

    return {
        numbers[0].asNumber(),
        numbers[1].asNumber(),
        numbers[2].asNumber(),
        numbers[3].asNumber(),
    };
}


// Whether two quaternions turn an object the same way, whatever their lengths and signs.
static bool alike(Quat one, Quat other) {
    Quat first = unit(one);
    Quat second = unit(other);

    // A quaternion and its negative are one rotation.
    double dot = first.x * second.x + first.y * second.y + first.z * second.z + first.w * second.w;
    double sign = dot < 0 ? -1 : 1;

    Quat gap{
        first.x - sign * second.x,
        first.y - sign * second.y,
        first.z - sign * second.z,
        first.w - sign * second.w,
    };

    return std::hypot(std::hypot(gap.x, gap.y), std::hypot(gap.z, gap.w)) <= sameRotation;
}


// Gives back the inspector's rows for the object, top to bottom.
std::vector<Entry> entries(const World& world, Id object) {
    if (!world.has(object)) {
        return {};
    }

    auto held = world.components(object);
    auto placing = [](const std::string& name) { return name == "transform"; };
    std::ranges::stable_partition(held, placing);

    std::vector<Entry> listed;

    for (const auto& component : held) {
        for (const auto& field : world.schema.find(component)->fields) {
            Json value = world.get(object, component, field.name).value();
            bool set = value != field.fallback;

            if (field.kind == Field::Kind::quat) {
                Quat turn = quaternion(value);
                set = !alike(turn, quaternion(field.fallback));

                Vec3 degrees = angles(turn);
                value = Json::List{degrees.x, degrees.y, degrees.z};
            }

            listed.push_back({
                component,
                field.name,
                label(field.name),
                field.unit,
                field.kind,
                std::move(value),
                set,
            });
        }
    }

    return listed;
}


// Gives back the names of the components that could be added.
std::vector<std::string> addable(const World& world, Id object, std::string_view find) {
    if (!world.has(object)) {
        return {};
    }

    auto held = world.components(object);
    std::string wanted = lowered(find);

    // The schema gives the components by name, so each of these is in that order too.
    std::vector<std::string> starting;
    std::vector<std::string> holding;

    for (const Component* component : world.schema.all()) {
        if (std::ranges::binary_search(held, component->name)) {
            continue;
        }

        size_t found = lowered(component->name).find(wanted);

        if (found == 0) {
            starting.push_back(component->name);
        } else if (found != std::string::npos) {
            holding.push_back(component->name);
        }
    }

    starting.insert(starting.end(), holding.begin(), holding.end());
    return starting;
}

} // namespace orrery::editor
