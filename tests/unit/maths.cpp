#include "core/maths.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

using namespace orrery;

// For one turn or one ray, where only the last few digits of a double can be off.
constexpr double turnSlack = 1e-12;

// For a trip there and back, where the rounding of each step adds up.
constexpr double tripSlack = 1e-9;


// How far apart two rotations put a point, at worst, over the three axes.
static double apart(Quat left, Quat right) {
    double worst = 0;
    for (Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}) {
        worst = std::max(worst, length(rotate(left, axis) - rotate(right, axis)));
    }

    return worst;
}


// The largest difference between a cell of one matrix and the same cell of the other.
static double apart(const Mat4& left, const Mat4& right) {
    double worst = 0;
    for (int index = 0; index < 16; index++) {
        worst = std::max(worst, std::abs(left.cell[index] - right.cell[index]));
    }

    return worst;
}


// A matrix that scales, then turns, then moves.
static Mat4 placed(Vec3 scale, Quat turn, Vec3 move) {
    Vec3 first = rotate(turn, {scale.x, 0, 0});
    Vec3 second = rotate(turn, {0, scale.y, 0});
    Vec3 third = rotate(turn, {0, 0, scale.z});

    return {{
        first.x, first.y, first.z, 0,    //
        second.x, second.y, second.z, 0, //
        third.x, third.y, third.z, 0,    //
        move.x, move.y, move.z, 1        //
    }};
}


TEST_CASE("a quarter turn about Y takes X to minus Z") {
    Vec3 turned = rotate(about({0, 1, 0}, 90), {1, 0, 0});
    CHECK(length(turned - Vec3{0, 0, -1}) < turnSlack);
}


TEST_CASE("an axis of any length turns by the same amount") {
    CHECK(apart(about({0, 7, 0}, 90), about({0, 1, 0}, 90)) < turnSlack);
    CHECK(about({0, 0, 0}, 90) == Quat{});
}


TEST_CASE("angles turn about Y first, then X, then Z, each about the object's own axis") {
    CHECK(length(rotate(rotation({90, 90, 0}), {0, 0, -1}) - Vec3{0, 1, 0}) < turnSlack);
    CHECK(length(rotate(rotation({0, 90, 90}), {1, 0, 0}) - Vec3{0, 1, 0}) < turnSlack);
    CHECK(length(rotate(rotation({90, 0, 90}), {1, 0, 0}) - Vec3{0, 0, 1}) < turnSlack);
}


TEST_CASE("angles survive being made into a rotation and read back") {
    CHECK(length(angles(rotation({10, 20, 30})) - Vec3{10, 20, 30}) < tripSlack);
    CHECK(length(angles(rotation({-80, 170, -135})) - Vec3{-80, 170, -135}) < tripSlack);
}


TEST_CASE("a rotation saved with a length other than 1 reads as the same angles") {
    Quat once = rotation({10, 20, 30});
    Quat twice{once.x * 2, once.y * 2, once.z * 2, once.w * 2};
    CHECK(length(angles(twice) - Vec3{10, 20, 30}) < tripSlack);
}


TEST_CASE("looking straight up or down reads back with no Z and the same rotation") {
    for (double up : {90.0, -90.0}) {
        for (double turn : {0.0, 30.0, 135.0, -170.0}) {
            Quat before = rotation({up, turn, 40});
            Vec3 read = angles(before);
            CHECK(std::abs(read.x - up) < tripSlack);
            CHECK(read.z == 0);
            CHECK(apart(rotation(read), before) < tripSlack);
        }
    }
}


TEST_CASE("angles read just short of straight up still make the same rotation") {
    for (double shortOf : {1e-4, 1e-7, 1e-10, 1e-13}) {
        Quat before = rotation({90 - shortOf, 30, 40});
        CHECK(apart(rotation(angles(before)), before) < tripSlack);
    }
}


TEST_CASE("a rotation of four zeros is no rotation") { CHECK(unit({0, 0, 0, 0}) == Quat{}); }


TEST_CASE("a vector of zeros stays zeros when its length is made 1") {
    CHECK(unit(Vec3{}) == Vec3{});
    CHECK(unit(Vec3{0, 3, 4}) == Vec3{0, 0.6, 0.8});
}


TEST_CASE("a matrix keeps where the origin goes in cells 12 to 14") {
    Mat4 matrix = placed({2, 3, 4}, about({0, 1, 0}, 90), {5, 6, 7});
    CHECK(matrix * Vec3{} == Vec3{5, 6, 7});
    CHECK(matrix.cell[12] == 5);
    CHECK(matrix.cell[13] == 6);
    CHECK(matrix.cell[14] == 7);
}


TEST_CASE("two matrices multiplied move a point by the second one first") {
    Mat4 turn = placed({1, 1, 1}, about({0, 1, 0}, 90), {});
    Mat4 move = placed({1, 1, 1}, {}, {1, 0, 0});
    CHECK(length((turn * move) * Vec3{} - Vec3{0, 0, -1}) < turnSlack);
    CHECK(length((move * turn) * Vec3{} - Vec3{1, 0, 0}) < turnSlack);
}


TEST_CASE("a matrix times its inverse changes nothing") {
    Mat4 parent = placed({2, 0.5, 3}, rotation({10, 20, 30}), {4, -5, 6});
    // A turned child under uneven scale is skewed, which the inverse has to undo as well.
    Mat4 matrix = parent * placed({1, 4, 1}, rotation({40, 50, 60}), {1, 2, 3});
    CHECK(apart(matrix * inverse(matrix), Mat4{}) < tripSlack);
    CHECK(apart(inverse(matrix) * matrix, Mat4{}) < tripSlack);
}


TEST_CASE("a matrix with no inverse comes back as the identity") {
    CHECK(inverse(placed({0, 1, 1}, rotation({10, 20, 30}), {4, 5, 6})) == Mat4{});
    CHECK(inverse(placed({0, 0, 0}, {}, {4, 5, 6})) == Mat4{});
    // The determinant isn't 0 here, and dividing by it still overflows.
    CHECK(inverse(placed({1e-320, 1, 1}, {}, {})) == Mat4{});
}


TEST_CASE("a matrix flattened by rounding comes back as the identity") {
    // A zero scale between two turned objects. The determinant rounds to something tiny that isn't 0.
    Mat4 above = placed({1, 1, 1}, rotation({10, 20, 30}), {});
    Mat4 flat = placed({0, 1, 1}, {}, {});
    Mat4 below = placed({1, 1, 1}, rotation({40, 50, 60}), {1, 2, 3});
    CHECK(inverse(above * flat * below) == Mat4{});
}


TEST_CASE("two small scales on turned objects still have an inverse") {
    Mat4 parent = placed({0.001, 1, 1}, rotation({10, 20, 30}), {});
    Mat4 matrix = parent * placed({0.001, 1, 1}, rotation({40, 50, 60}), {1, 2, 3});
    CHECK(apart(matrix * inverse(matrix), Mat4{}) < tripSlack);
}


TEST_CASE("a moved box is the box round its turned corners") {
    Box box = moved({{1, 2, 3}, {4, 5, 6}}, placed({1, 1, 1}, about({0, 1, 0}, 90), {10, 0, 0}));
    CHECK(length(box.least - Vec3{13, 2, -4}) < turnSlack);
    CHECK(length(box.most - Vec3{16, 5, -1}) < turnSlack);
}


TEST_CASE("a ray meets a box at its near face and misses one beside it") {
    Box box{{-0.5, -0.5, -0.5}, {0.5, 0.5, 0.5}};
    CHECK(hit(Ray{{0, 0, 5}, {0, 0, -1}}, box) == 4.5);
    CHECK_FALSE(hit(Ray{{2, 0, 5}, {0, 0, -1}}, box));
    CHECK_FALSE(hit(Ray{{0, 0, 5}, unit(Vec3{1, 0, -1})}, box));
}


TEST_CASE("a ray starting inside a box meets it at once") {
    Box box{{-1, -1, -1}, {1, 1, 1}};
    CHECK(hit(Ray{{0, 0, 0}, {0, 0, -1}}, box) == 0);
}


TEST_CASE("a box behind a ray isn't met") {
    Box box{{-1, -1, -1}, {1, 1, 1}};
    CHECK_FALSE(hit(Ray{{0, 0, 5}, {0, 0, 1}}, box));
}


TEST_CASE("a ray running level with a box's side meets it") {
    Box box{{-1, -1, -1}, {1, 1, 1}};
    CHECK(hit(Ray{{1, 0, 5}, {0, 0, -1}}, box) == 4);
    CHECK(hit(Ray{{-1, -1, 5}, {0, 0, -1}}, box) == 4);
}


TEST_CASE("a ray meets a triangle from either side and on its edge") {
    Vec3 a{0, 0, 0}, b{1, 0, 0}, c{0, 1, 0};
    CHECK(hit(Ray{{0.25, 0.25, 3}, {0, 0, -1}}, a, b, c) == 3);
    CHECK(hit(Ray{{0.25, 0.25, -2}, {0, 0, 1}}, a, b, c) == 2);
    CHECK(hit(Ray{{0.5, 0, 3}, {0, 0, -1}}, a, b, c) == 3);
    CHECK(hit(Ray{{0, 0, 3}, {0, 0, -1}}, a, b, c) == 3);
    CHECK_FALSE(hit(Ray{{0.75, 0.75, 3}, {0, 0, -1}}, a, b, c));
    CHECK_FALSE(hit(Ray{{0.25, 0.25, 3}, {0, 0, 1}}, a, b, c));
}


TEST_CASE("a ray aimed at the edge two triangles share meets one of them") {
    Vec3 a{0.1, 0.2, 0.3}, b{3.7, 1.9, -0.8}, c{2.9, -1.3, 0.4}, d{0.6, 2.8, 0.1};
    Vec3 from{1.3, 0.7, 9.1};
    for (int step = 1; step < 1000; step++) {
        Vec3 onEdge = a + (b - a) * (step / 1000.0);
        Ray ray{from, unit(onEdge - from)};
        CHECK((hit(ray, a, b, c) || hit(ray, b, a, d)));
    }
}


TEST_CASE("a ray along a triangle's plane misses it") {
    Ray ray{{-1, 0.25, 0}, {1, 0, 0}};
    CHECK_FALSE(hit(ray, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}));
}


TEST_CASE("a triangle with no area is never met") {
    Ray ray{{1, 0, 3}, {0, 0, -1}};
    CHECK_FALSE(hit(ray, {0, 0, 0}, {1, 0, 0}, {2, 0, 0}));
}
