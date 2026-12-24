// Where an object is in the world, through all its parents.

#include "world/pose.h"

#include <algorithm>
#include <cmath>

namespace orrery {

// under() gives a number back as its value at 12 decimals when it's within this of it, as a share of
// the number for one over 1, so that a scale of 1 doesn't come back as 0.9999999999999999. Over 500
// trips under a parent and back, unrounded, within 10 m of the origin, the worst position was 3.6e-15
// out, a scale 9e-16 and a rotation 3e-16. Positions are further out the further the parent is.
constexpr double noise = 4e-15;

// 1 over the last decimal that's kept.
constexpr double steps = 1e12;

// The share of a column that has to stand square to another before it says which way an axis points.
constexpr double parallel = 1e-12;


// The value without its rounding noise. A number that's further than that from 12 decimals is kept
// whole, so that a third can be multiplied back up to 1.
static double snapped(double value) {
    double rounded = std::round(value * steps) / steps;
    bool close = std::abs(value - rounded) <= noise * std::max(1.0, std::abs(value));

    // Adding 0 turns -0, which a file would spell differently, into 0.
    return (close ? rounded : value) + 0.0;
}


// Three axes of length 1, square to each other and right handed, that follow the columns as far as
// they can. A column of zeros has no direction, and the axis is filled from the others.
static void square(Vec3 (&axes)[3], const Vec3 (&columns)[3]) {
    const Vec3 world[3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

    int first = 0;
    while (first < 3 && columns[first] == Vec3{}) {
        first++;
    }

    // Nothing to go on, which is no rotation.
    if (first == 3) {
        std::copy_n(world, 3, axes);
        return;
    }

    int next = (first + 1) % 3;
    int last = (first + 2) % 3;
    axes[first] = unit(columns[first]);

    // The next column says where the next axis points. Failing that the last one does, and failing
    // both, the world's own axes, which leave an unturned object unturned.
    Vec3 toNext = cross(axes[first], unit(columns[next]));
    Vec3 toLast = cross(unit(columns[last]), axes[first]);

    if (length(toNext) > parallel) {
        axes[last] = unit(toNext);
        axes[next] = cross(axes[last], axes[first]);
    } else if (length(toLast) > parallel) {
        axes[next] = unit(toLast);
        axes[last] = cross(axes[first], axes[next]);
    } else {
        Vec3 spare = cross(axes[first], world[next]);
        if (length(spare) <= parallel) {
            spare = cross(world[last], axes[first]);
            axes[next] = unit(spare);
            axes[last] = cross(axes[first], axes[next]);
        } else {
            axes[last] = unit(spare);
            axes[next] = cross(axes[last], axes[first]);
        }
    }
}


// The rotation that takes X, Y and Z to these three axes, with w at 0 or above.
static Quat facing(const Vec3 (&axes)[3]) {
    auto [right, up, back] = axes;

    // Four times each part squared.
    double forX = 1 + right.x - up.y - back.z;
    double forY = 1 - right.x + up.y - back.z;
    double forZ = 1 - right.x - up.y + back.z;
    double forW = 1 + right.x + up.y + back.z;
    double largest = std::max({forX, forY, forZ, forW});

    // Each of these is the rotation times four of one part. The one for the largest part keeps its
    // digits, and unit() takes the factor out.
    Quat turn;
    if (largest == forW) {
        turn = {up.z - back.y, back.x - right.z, right.y - up.x, forW};
    } else if (largest == forX) {
        turn = {forX, up.x + right.y, back.x + right.z, up.z - back.y};
    } else if (largest == forY) {
        turn = {up.x + right.y, forY, back.y + up.z, back.x - right.z};
    } else {
        turn = {back.x + right.z, back.y + up.z, forZ, right.y - up.x};
    }

    turn = unit(turn);
    if (turn.w < 0) {
        turn = {-turn.x, -turn.y, -turn.z, -turn.w};
    }

    return turn;
}


// The matrix that scales, then turns, then moves, as the transform says.
Mat4 local(const Transform& transform) {
    auto [x, y, z, w] = transform.rotation;
    Quat turn = unit(Quat{x, y, z, w});

    Vec3 right = rotate(turn, {transform.scale[0], 0, 0});
    Vec3 up = rotate(turn, {0, transform.scale[1], 0});
    Vec3 back = rotate(turn, {0, 0, transform.scale[2]});

    return {{
        right.x, right.y, right.z, 0,                                          // X
        up.x, up.y, up.z, 0,                                                   // Y
        back.x, back.y, back.z, 0,                                             // Z
        transform.position[0], transform.position[1], transform.position[2], 1 // origin
    }};
}


// The object in the world, through every parent.
Mat4 pose(const World& world, Id id) {
    Mat4 posed;

    // A loop, so that a deep tree can't run out of stack. World::parent throws for an ID that isn't
    // here, the empty one included, which is why the first turn always runs.
    Id each = id;
    do {
        Id above = world.parent(each);
        if (const Transform* held = world.read<Transform>(each)) {
            posed = local(*held) * posed;
        }

        each = above;
    } while (each);

    return posed;
}


// The transform that gives this pose under that parent, or at the top for an empty parent.
Transform under(const World& world, Id parent, const Mat4& wanted) {
    Mat4 within = parent ? inverse(pose(world, parent)) * wanted : wanted;
    const double* cell = within.cell;

    Vec3 columns[3]{
        {cell[0], cell[1], cell[2]},
        {cell[4], cell[5], cell[6]},
        {cell[8], cell[9], cell[10]},
    };
    double scale[3]{length(columns[0]), length(columns[1]), length(columns[2])};

    // A scale that would be given back as 0 leaves a column that's all noise, with no direction.
    for (int axis = 0; axis < 3; axis++) {
        if (scale[axis] <= parallel) {
            scale[axis] = 0;
            columns[axis] = {};
        }
    }

    // No rotation can mirror, so a mirrored matrix takes the minus on its X scale.
    if (dot(columns[0], cross(columns[1], columns[2])) < 0) {
        scale[0] = -scale[0];
        columns[0] = columns[0] * -1;
    }

    Vec3 axes[3];
    square(axes, columns);
    Quat turn = facing(axes);

    return {
        {snapped(cell[12]), snapped(cell[13]), snapped(cell[14])},
        {snapped(turn.x), snapped(turn.y), snapped(turn.z), snapped(turn.w)},
        {snapped(scale[0]), snapped(scale[1]), snapped(scale[2])},
    };
}

} // namespace orrery
