// Vectors, rotations, matrices and rays in doubles, for placing things and finding them.

#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>

namespace orrery {

inline constexpr double radiansPerDegree = std::numbers::pi / 180;

// The cosine of X, under which angles() takes X to be straight up or down. Rounding leaves about
// 1e-16 there instead of 0.
inline constexpr double straightUp = 1e-12;

// A matrix's determinant as a share of its three columns' lengths multiplied, under which inverse()
// takes it to be flat. Rounding leaves about 1e-16 on a flat one, which a hundred levels of parents
// can multiply, and two scales of a thousandth on turned objects are still far above it.
inline constexpr double flatShare = 1e-12;


struct Vec3 {
    double x = 0, y = 0, z = 0;

    bool operator==(const Vec3&) const = default;
};

// A rotation. rotate() needs it to have length 1, and unit() gives it that.
struct Quat {
    double x = 0, y = 0, z = 0, w = 1;

    bool operator==(const Quat&) const = default;
};

// Column by column, so cell[12] to cell[14] is where the origin goes. It only moves, turns, scales
// or skews: the last row is always 0, 0, 0, 1, and the functions here count on that. A projection
// doesn't belong in one.
struct Mat4 {
    double cell[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    bool operator==(const Mat4&) const = default;
};

struct Ray {
    Vec3 from, along; // along has length 1

    bool operator==(const Ray&) const = default;
};

struct Box {
    Vec3 least, most;

    bool operator==(const Box&) const = default;
};


// The sum of two vectors.
inline Vec3 operator+(Vec3 left, Vec3 right) {
    return {
        left.x + right.x,
        left.y + right.y,
        left.z + right.z,
    };
}


// The way from right to left.
inline Vec3 operator-(Vec3 left, Vec3 right) {
    return {
        left.x - right.x,
        left.y - right.y,
        left.z - right.z,
    };
}


// The vector made this many times as long.
inline Vec3 operator*(Vec3 vector, double times) {
    return {
        vector.x * times,
        vector.y * times,
        vector.z * times,
    };
}


// The vector with each part divided.
inline Vec3 operator/(Vec3 vector, double by) {
    return {
        vector.x / by,
        vector.y / by,
        vector.z / by,
    };
}


// The dot product.
inline double dot(Vec3 left, Vec3 right) {
    double flat = left.x * right.x + left.y * right.y;
    return flat + left.z * right.z;
}


// The cross product, which stands square to both.
inline Vec3 cross(Vec3 left, Vec3 right) {
    return {
        left.y * right.z - left.z * right.y,
        left.z * right.x - left.x * right.z,
        left.x * right.y - left.y * right.x,
    };
}


// How long the vector is.
inline double length(Vec3 vector) { return std::hypot(vector.x, vector.y, vector.z); }


// The same direction with length 1. Zeros come back as zeros, as dividing by their length would
// give NaN.
inline Vec3 unit(Vec3 vector) {
    double size = length(vector);
    if (size == 0) {
        return {};
    }

    return vector / size;
}


// The same rotation with length 1. Four zeros come back as no rotation.
inline Quat unit(Quat rotation) {
    // Two at a time, so that squaring a huge number from a file can't overflow.
    double first = std::hypot(rotation.x, rotation.y);
    double second = std::hypot(rotation.z, rotation.w);
    double size = std::hypot(first, second);
    if (size == 0) {
        return {};
    }

    return {rotation.x / size, rotation.y / size, rotation.z / size, rotation.w / size};
}


// The rotation that does inner first and then outer.
inline Quat operator*(Quat outer, Quat inner) {
    return {
        outer.w * inner.x + outer.x * inner.w + outer.y * inner.z - outer.z * inner.y,
        outer.w * inner.y - outer.x * inner.z + outer.y * inner.w + outer.z * inner.x,
        outer.w * inner.z + outer.x * inner.y - outer.y * inner.x + outer.z * inner.w,
        outer.w * inner.w - outer.x * inner.x - outer.y * inner.y - outer.z * inner.z,
    };
}


// A turn of this many degrees about the axis, which can be any length. An axis of zeros gives no
// rotation.
inline Quat about(Vec3 axis, double degrees) {
    double half = degrees * radiansPerDegree / 2;
    Vec3 part = unit(axis) * std::sin(half);

    return unit(Quat{part.x, part.y, part.z, std::cos(half)});
}


// Where the rotation takes the point. The rotation has length 1.
inline Vec3 rotate(Quat turn, Vec3 point) {
    Vec3 axis{turn.x, turn.y, turn.z};
    Vec3 twice = cross(axis, point) * 2;

    return point + twice * turn.w + cross(axis, twice);
}


// The rotation for degrees about X, Y and Z, each about the object's own axis: Y first, then X,
// then Z, as a head turns and then tilts. A point therefore meets the Z turn first.
inline Quat rotation(Vec3 degrees) {
    Quat heading = about({0, 1, 0}, degrees.y);
    Quat tilt = about({1, 0, 0}, degrees.x);
    Quat roll = about({0, 0, 1}, degrees.z);

    return heading * tilt * roll;
}


// The degrees about X, Y and Z that rotation() turns back into this rotation. With X at 90 or -90,
// Y and Z turn about the same line, so Z comes back as 0 and Y carries the whole turn.
inline Vec3 angles(Quat rotation) {
    Quat turn = unit(rotation);

    // Where the turn takes each axis, which are the columns of its matrix.
    Vec3 right = rotate(turn, {1, 0, 0});
    Vec3 up = rotate(turn, {0, 1, 0});
    Vec3 back = rotate(turn, {0, 0, 1});

    // atan2 throughout, as asin loses half its digits near 1 and gives NaN just past it.
    double level = std::hypot(right.y, up.y); // the cosine of X
    double x = std::atan2(-back.y, level);
    double z = level > straightUp ? std::atan2(right.y, up.y) : 0;

    // Y is worked out from the Z chosen above, so the two agree even where Z on its own is mostly
    // rounding.
    double sine = std::sin(z);
    double cosine = std::cos(z);
    double y = std::atan2(sine * up.z - cosine * right.z, cosine * right.x - sine * up.x);

    return Vec3{x, y, z} / radiansPerDegree;
}


// The matrix that does inner first and then outer.
inline Mat4 operator*(const Mat4& outer, const Mat4& inner) {
    Mat4 product;

    for (int column = 0; column < 4; column++) {
        for (int row = 0; row < 4; row++) {
            double sum = 0;
            for (int step = 0; step < 4; step++) {
                sum += outer.cell[step * 4 + row] * inner.cell[column * 4 + step];
            }

            product.cell[column * 4 + row] = sum;
        }
    }

    return product;
}


// Where the matrix takes the point.
inline Vec3 operator*(const Mat4& matrix, Vec3 point) {
    const double* cell = matrix.cell;

    return {
        cell[0] * point.x + cell[4] * point.y + cell[8] * point.z + cell[12],
        cell[1] * point.x + cell[5] * point.y + cell[9] * point.z + cell[13],
        cell[2] * point.x + cell[6] * point.y + cell[10] * point.z + cell[14],
    };
}


// The matrix that undoes this one, or the identity when nothing can.
inline Mat4 inverse(const Mat4& matrix) {
    const double* cell = matrix.cell;
    Vec3 first{cell[0], cell[1], cell[2]};
    Vec3 second{cell[4], cell[5], cell[6]};
    Vec3 third{cell[8], cell[9], cell[10]};
    Vec3 move{cell[12], cell[13], cell[14]};

    // The share is measured on columns of length 1, as multiplying three lengths can overflow.
    if (std::abs(dot(unit(first), cross(unit(second), unit(third)))) < flatShare) {
        return {};
    }

    double determinant = dot(first, cross(second, third));
    Vec3 top = cross(second, third) / determinant;
    Vec3 middle = cross(third, first) / determinant;
    Vec3 bottom = cross(first, second) / determinant;

    Mat4 undone{{
        top.x, middle.x, bottom.x, 0,                              // first column
        top.y, middle.y, bottom.y, 0,                              // second
        top.z, middle.z, bottom.z, 0,                              // third
        -dot(top, move), -dot(middle, move), -dot(bottom, move), 1 // where the origin goes
    }};

    // A scale too small to divide by leaves infinity or NaN here. Either would reach a transform,
    // and writing that throws.
    if (!std::ranges::all_of(undone.cell, [](double each) { return std::isfinite(each); })) {
        return {};
    }

    return undone;
}


// The box, square to the axes, round the eight corners of the moved box.
inline Box moved(const Box& box, const Mat4& matrix) {
    Vec3 start = matrix * box.least;
    Box around{start, start};

    // Each of the corner's three bits picks the least or the most along one axis.
    for (int corner = 1; corner < 8; corner++) {
        Vec3 point = matrix * Vec3{
                                  corner & 1 ? box.most.x : box.least.x,
                                  corner & 2 ? box.most.y : box.least.y,
                                  corner & 4 ? box.most.z : box.least.z,
                              };

        around.least = {
            std::min(around.least.x, point.x),
            std::min(around.least.y, point.y),
            std::min(around.least.z, point.z),
        };
        around.most = {
            std::max(around.most.x, point.x),
            std::max(around.most.y, point.y),
            std::max(around.most.z, point.z),
        };
    }

    return around;
}


// How far along the ray it meets the box, which is 0 when it starts inside. Nothing when it misses.
inline std::optional<double> hit(const Ray& ray, const Box& box) {
    const double from[]{ray.from.x, ray.from.y, ray.from.z};
    const double along[]{ray.along.x, ray.along.y, ray.along.z};
    const double least[]{box.least.x, box.least.y, box.least.z};
    const double most[]{box.most.x, box.most.y, box.most.z};

    // The stretch of the ray that's between the box's faces on every axis so far.
    double entry = 0;
    double exit = std::numeric_limits<double>::infinity();

    for (int axis = 0; axis < 3; axis++) {
        // A ray level with a face would divide 0 by 0 below.
        if (along[axis] == 0) {
            if (from[axis] < least[axis] || from[axis] > most[axis]) {
                return std::nullopt;
            }

            continue;
        }

        double toLeast = (least[axis] - from[axis]) / along[axis];
        double toMost = (most[axis] - from[axis]) / along[axis];
        entry = std::max(entry, std::min(toLeast, toMost));
        exit = std::min(exit, std::max(toLeast, toMost));
    }

    if (entry > exit) {
        return std::nullopt;
    }

    return entry;
}


// How far along the ray it meets the triangle, from either side, edges included. Nothing when it
// misses.
inline std::optional<double> hit(const Ray& ray, Vec3 a, Vec3 b, Vec3 c) {
    Vec3 first = a - ray.from;
    Vec3 second = b - ray.from;
    Vec3 third = c - ray.from;

    // Which side of each edge the ray passes. Two triangles sharing an edge get exactly opposite
    // numbers for it, so rounding can't let a ray slip between them.
    double pastFirst = dot(ray.along, cross(second, third));
    double pastSecond = dot(ray.along, cross(third, first));
    double pastThird = dot(ray.along, cross(first, second));

    bool left = pastFirst < 0 || pastSecond < 0 || pastThird < 0;
    bool right = pastFirst > 0 || pastSecond > 0 || pastThird > 0;
    double whole = pastFirst + pastSecond + pastThird;

    // A whole of 0 is a ray along the triangle's plane, or a triangle with no area.
    if ((left && right) || whole == 0) {
        return std::nullopt;
    }

    // Each number is also the share of the corner across from its edge in the point that's met.
    Vec3 met = (first * pastFirst + second * pastSecond + third * pastThird) / whole;
    double distance = dot(met, ray.along);
    if (distance < 0) {
        return std::nullopt;
    }

    return distance;
}

} // namespace orrery
