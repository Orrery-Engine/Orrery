// What a ray meets in a world, and how much room each object takes up in it.
#include "editor/pick.h"

#include "describe/builtin.h"
#include "world/pose.h"

#include <cmath>
#include <limits>
#include <vector>

namespace orrery::editor {

// Metres from an object's origin within which a ray meets it when it has no triangles to meet. A
// ball 0.25 m across is big enough to click and small enough to leave what's beside it clickable.
constexpr double reach = 0.125;

// Metres from the middle of the stand-in to each of its faces, in the object's own space. It has to
// match the box the renderer draws where a model failed, or a click misses what's on screen.
constexpr float halfSide = 0.5f;


// The stand-in as a model, so that met() can take it through any turn and scale.
static Model cube() {
    Model model;

    // Each of a corner's three bits picks the low or the high side along one axis.
    for (int corner = 0; corner < 8; corner++) {
        float x = corner & 1 ? halfSide : -halfSide;
        float y = corner & 2 ? halfSide : -halfSide;
        float z = corner & 4 ? halfSide : -halfSide;
        model.vertices.push_back({{x, y, z}});
    }

    // Two triangles a face, a face a line: -X, +X, -Y, +Y, -Z and +Z.
    model.indices = {
        0, 2, 6, 0, 6, 4, //
        1, 3, 7, 1, 7, 5, //
        0, 1, 5, 0, 5, 4, //
        2, 3, 7, 2, 7, 6, //
        0, 1, 3, 0, 3, 2, //
        4, 5, 7, 4, 7, 6,
    };

    model.parts.push_back({0, uint32_t(model.indices.size()), 0});
    model.box = {{-halfSide, -halfSide, -halfSide}, {halfSide, halfSide, halfSide}};

    return model;
}


static const Model standIn = cube();


// What an object naming this model is met by: the model once it's in, the stand-in when its import
// failed, and null while it's still importing.
static const Model* shape(Models& models, Id asset) {
    // find comes first, as a model whose next export is broken has a fault and still has its old
    // triangles.
    if (const Model* model = models.find(asset)) {
        return model;
    }

    return models.fault(asset) ? &standIn : nullptr;
}


// Whether every number in the box is one that can be worked with.
static bool finite(const Box& box) {
    for (Vec3 corner : {box.least, box.most}) {
        if (!std::isfinite(corner.x) || !std::isfinite(corner.y) || !std::isfinite(corner.z)) {
            return false;
        }
    }

    return true;
}


// The model's box in the world, or nothing when a number in it isn't finite. The model's own box
// is looked at first, as moved() can drop a corner that isn't a number and give a box that's too
// small.
static std::optional<Box> placed(const Model& model, const Mat4& pose) {
    if (!finite(model.box)) {
        return std::nullopt;
    }

    Box box = moved(model.box, pose);
    if (!finite(box)) {
        return std::nullopt;
    }

    return box;
}


// How far along the ray it meets the ball about this point. Nothing when it misses, when the ball
// is behind it, and when it starts inside, so that a lamp by the eye doesn't take every click.
static std::optional<double> ball(const Ray& ray, Vec3 centre) {
    Vec3 toCentre = centre - ray.from;
    if (length(toCentre) <= reach) {
        return std::nullopt;
    }

    double ahead = dot(toCentre, ray.along);
    double aside = length(toCentre - ray.along * ahead);

    if (aside > reach || ahead < 0) {
        return std::nullopt;
    }

    return ahead - std::sqrt(reach * reach - aside * aside);
}


// How far along the ray it meets the model standing at this pose, or nothing. The corners are taken
// into the world and the ray stays where it is, as hit() needs its direction to have length 1.
std::optional<double> met(const Model& model, const Mat4& pose, const Ray& ray) {
    // The box is much quicker to ask than the triangles. A damaged one says nothing either way.
    auto box = placed(model, pose);
    if (box && !hit(ray, *box)) {
        return std::nullopt;
    }

    auto corner = [&](size_t index) {
        const float* at = model.vertices[model.indices[index]].position;
        return pose * Vec3{at[0], at[1], at[2]};
    };

    std::optional<double> nearest;

    for (const Part& part : model.parts) {
        size_t end = size_t(part.first) + part.count;

        // One or two indices left at the end of a part aren't a triangle.
        for (size_t first = part.first; first + 3 <= end; first += 3) {
            auto distance = hit(ray, corner(first), corner(first + 1), corner(first + 2));

            // hit() says yes to a corner that isn't a number, wherever the ray is, and gives a
            // distance that isn't one either.
            if (!distance || !std::isfinite(*distance)) {
                continue;
            }

            if (!nearest || *distance < *nearest) {
                nearest = distance;
            }
        }
    }

    return nearest;
}


// The object the ray meets first, or nothing.
std::optional<Id> pick(const World& world, Models& models, const Ray& ray) {
    std::optional<Id> picked;
    double nearest = std::numeric_limits<double>::infinity();

    // In ID order, so keeping only what's strictly nearer leaves a tie with the lower ID.
    for (Id id : world.all()) {
        Mat4 at = pose(world, id);
        const Mesh* mesh = world.read<Mesh>(id);
        std::optional<double> distance;

        if (mesh && mesh->model) {
            if (const Model* model = shape(models, mesh->model)) {
                distance = met(*model, at, ray);
            }
        } else {
            distance = ball(ray, at * Vec3{});
        }

        if (distance && *distance < nearest) {
            picked = id;
            nearest = *distance;
        }
    }

    return picked;
}


// The box in the world round the object and everything under it.
Box bounds(const World& world, Models& models, Id object) {
    double endless = std::numeric_limits<double>::infinity();
    Box around{{endless, endless, endless}, {-endless, -endless, -endless}};

    // A list still to visit rather than recursion.
    std::vector<Id> waiting{object};

    while (!waiting.empty()) {
        Id id = waiting.back();
        waiting.pop_back();

        // pose comes first, as it's what throws for an ID that isn't in the world.
        Mat4 at = pose(world, id);
        const Mesh* mesh = world.read<Mesh>(id);
        const Model* model = mesh && mesh->model ? shape(models, mesh->model) : nullptr;

        std::optional<Box> box;
        if (model) {
            box = placed(*model, at);
        }

        if (!box) {
            Vec3 centre = at * Vec3{};
            Vec3 half{reach, reach, reach};
            box = Box{centre - half, centre + half};
        }

        around.least = {
            std::min(around.least.x, box->least.x),
            std::min(around.least.y, box->least.y),
            std::min(around.least.z, box->least.z),
        };
        around.most = {
            std::max(around.most.x, box->most.x),
            std::max(around.most.y, box->most.y),
            std::max(around.most.z, box->most.z),
        };

        for (Id child : world.children(id)) {
            waiting.push_back(child);
        }
    }

    return around;
}

} // namespace orrery::editor
