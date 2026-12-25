#include "editor/pick.h"

#include "asset/gltf.h"
#include "core/platform.h"
#include "describe/builtin.h"
#include "world/pose.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace orrery;
using namespace orrery::editor;

namespace disk = std::filesystem;

namespace {

constexpr double notANumber = std::numeric_limits<double>::quiet_NaN();


// The text of the box model that sits beside these tests, half a metre each way about its origin.
std::string box() {
    auto file = disk::path(__FILE__).parent_path() / "models" / "box.gltf";
    std::ifstream in(file, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    std::erase(text, '\r');

    return text;
}


// The box model with these nodes in place of its one, each using the box's mesh.
std::string built(const std::vector<std::string>& nodes) {
    std::string listed, roots;

    for (size_t node = 0; node < nodes.size(); node++) {
        std::string comma = node ? "," : "";
        listed += comma + nodes[node];
        roots += comma + std::to_string(node);
    }

    std::string text = box();

    std::pair<std::string, std::string> changes[]{
        {"{\"mesh\":0}", listed},
        {"{\"nodes\":[0]}", "{\"nodes\":[" + roots + "]}"},
    };

    for (const auto& [from, to] : changes) {
        size_t at = text.find(from);
        REQUIRE(at != std::string::npos);
        text.replace(at, from.size(), to);
    }

    return text;
}


// A top 2 by 1 m with its upper face 1 m up, on four legs 0.1 m thick near its corners.
std::string table() {
    std::vector<std::string> nodes{R"({"mesh":0,"translation":[0,0.95,0],"scale":[2,0.1,1]})"};

    for (const char* place : {"0.9,0.45,0.4", "-0.9,0.45,0.4", "0.9,0.45,-0.4", "-0.9,0.45,-0.4"}) {
        std::string node = R"({"mesh":0,"scale":[0.1,0.9,0.1],"translation":[)";
        nodes.push_back(node + place + "]}");
    }

    return built(nodes);
}


disk::path fresh() {
    static int made = 0;
    auto own = "orrery pick " + std::to_string(platform::pid());
    auto root = disk::temp_directory_path() / own / std::to_string(made++);
    disk::remove_all(root);
    disk::create_directories(root);

    return root;
}


// A world, and the models of a project of its own.
struct Level {
    disk::path root = fresh();
    Migrations migrations;
    Project project = Project::create(root / "project", "Test", migrations).value();
    Cache cache{root / "cache"};
    Random random{33};
    Schema schema;
    World world{schema};
    Models models{project, migrations, cache};

    Level() {
        builtin(schema);
        disk::create_directories(root / "project" / "models");
    }

    ~Level() {
        std::error_code ignored;
        disk::remove_all(root, ignored);
    }

    Id make() { return Id::make(Id::Kind::object, random); }

    // An object with a transform, under the parent or at the top.
    Id place(Id id, Vec3 position, Id parent = {}) {
        REQUIRE(world.create(id, "Object", parent).ok());
        REQUIRE(world.add(id, "transform").ok());

        Transform* transform = world.edit<Transform>(id);
        transform->position[0] = position.x;
        transform->position[1] = position.y;
        transform->position[2] = position.z;

        return id;
    }

    Id place(Vec3 position, Id parent = {}) { return place(make(), position, parent); }

    void turn(Id id, double degrees) {
        Quat turned = about({0, 1, 0}, degrees);
        Transform* transform = world.edit<Transform>(id);
        transform->rotation[0] = turned.x;
        transform->rotation[1] = turned.y;
        transform->rotation[2] = turned.z;
        transform->rotation[3] = turned.w;
    }

    void scale(Id id, Vec3 by) {
        Transform* transform = world.edit<Transform>(id);
        transform->scale[0] = by.x;
        transform->scale[1] = by.y;
        transform->scale[2] = by.z;
    }

    // A model file in the project, not yet asked for.
    Id asset(const std::string& name, const std::string& bytes) {
        std::ofstream(root / "project" / "models" / name, std::ios::binary) << bytes;
        Id id = Id::make(Id::Kind::asset, random);
        REQUIRE(project.addAsset({id, "models/" + name}).ok());

        return id;
    }

    // A model that's in by the time this returns.
    Id loaded(const std::string& name, const std::string& bytes) {
        Id id = asset(name, bytes);
        REQUIRE(models.wait(id).ok());

        return id;
    }

    void mesh(Id id, Id model) {
        REQUIRE(world.add(id, "mesh").ok());
        world.edit<Mesh>(id)->model = model;
    }

    void light(Id id) { REQUIRE(world.add(id, "light").ok()); }

    // A model whose import has failed by the time this returns.
    Id broken() {
        Id id = asset("notes.glb", "not a model");
        REQUIRE_FALSE(models.wait(id).ok());

        return id;
    }
};


// A model of triangles given corner by corner, every index in one part.
Model triangles(const std::vector<Vec3>& corners) {
    Model model;

    for (Vec3 corner : corners) {
        Vertex vertex{};
        vertex.position[0] = float(corner.x);
        vertex.position[1] = float(corner.y);
        vertex.position[2] = float(corner.z);

        model.indices.push_back(uint32_t(model.vertices.size()));
        model.vertices.push_back(vertex);
    }

    model.parts.push_back({0, uint32_t(model.indices.size()), 0});
    model.surfaces.push_back({});

    return model;
}


// A ray from this point, looking down -Z.
Ray forward(Vec3 from) { return {from, {0, 0, -1}}; }


// A ray from 3 m above this spot on the floor, looking straight down.
Ray downward(double x, double z) { return {{x, 3, z}, {0, -1, 0}}; }


void check(const Box& found, Vec3 least, Vec3 most) {
    CHECK(found.least.x == doctest::Approx(least.x).epsilon(1e-9));
    CHECK(found.least.y == doctest::Approx(least.y).epsilon(1e-9));
    CHECK(found.least.z == doctest::Approx(least.z).epsilon(1e-9));
    CHECK(found.most.x == doctest::Approx(most.x).epsilon(1e-9));
    CHECK(found.most.y == doctest::Approx(most.y).epsilon(1e-9));
    CHECK(found.most.z == doctest::Approx(most.z).epsilon(1e-9));
}

} // namespace


TEST_CASE_FIXTURE(Level, "a ray at a box picks it and a ray beside it picks nothing") {
    Id crate = place({0, 0, -5});
    mesh(crate, loaded("box.gltf", box()));

    // The box reaches 0.5 m either side of its origin.
    CHECK(pick(world, models, forward({0.49, 0, 0})) == crate);
    CHECK_FALSE(pick(world, models, forward({0.51, 0, 0})));
}


TEST_CASE_FIXTURE(Level, "of two boxes in line the nearer is picked") {
    Id model = loaded("box.gltf", box());
    auto [lower, higher] = std::minmax({make(), make()});

    // The nearer has the higher ID, so the order of the IDs can't pass for the distance.
    mesh(place(lower, {0, 0, -8}), model);
    mesh(place(higher, {0, 0, -5}), model);

    CHECK(pick(world, models, forward({0, 0, 0})) == higher);
}


TEST_CASE_FIXTURE(Level, "of two objects at one distance the lower ID is picked") {
    Id model = loaded("box.gltf", box());
    auto [lower, higher] = std::minmax({make(), make()});

    mesh(place(higher, {0, 0, -5}), model);
    mesh(place(lower, {0, 0, -5}), model);

    CHECK(pick(world, models, forward({0, 0, 0})) == lower);
}


TEST_CASE_FIXTURE(Level, "a ray through a table's legs picks what is behind") {
    Id legs = place({0, 0, 0});
    mesh(legs, loaded("table.gltf", table()));
    Id behind = place({0, 0.5, -3});
    mesh(behind, loaded("box.gltf", box()));

    // Halfway up and in the middle, the table's box is in the way and none of its triangles are.
    CHECK(pick(world, models, forward({0, 0.5, 3})) == behind);

    // The front right leg reaches from x 0.85 to 0.95.
    CHECK(pick(world, models, forward({0.9, 0.5, 3})) == legs);
}


TEST_CASE_FIXTURE(Level, "a turned and stretched box is met at its distance in the world") {
    const Model* model = models.wait(loaded("box.gltf", box())).value();

    // Stretched to 4 by 1 by 2 m and turned 30 degrees about Y, so the box's own X points along
    // (cos 30, 0, -sin 30) and its own Z along (sin 30, 0, cos 30).
    Id crate = place({10, 0, 0});
    turn(crate, 30);
    scale(crate, {4, 1, 2});

    // A point on the face 2 m along the box's X, off its middle both ways, and a start 7 m back
    // from it along a line that runs with no axis.
    double cosine = std::sqrt(3.0) / 2;
    double sine = 0.5;
    Vec3 face{10 + 2 * cosine + 0.4 * sine, 0.2, -2 * sine + 0.4 * cosine};
    Vec3 along = unit(Vec3{-1, -0.2, 0.5});

    auto distance = met(*model, pose(world, crate), {face - along * 7, along});

    REQUIRE(distance);
    CHECK(*distance == doctest::Approx(7).epsilon(1e-9));
}


TEST_CASE_FIXTURE(Level, "a lamp with no mesh is picked by its ball") {
    Id lamp = place({0, 0, -4});
    light(lamp);

    CHECK(pick(world, models, forward({0, 0, 0})) == lamp);
}


TEST_CASE_FIXTURE(Level, "a ball is 0.25 m across however the object is scaled") {
    Id lamp = place({0, 0, -4});
    scale(lamp, {10, 10, 10});

    CHECK(pick(world, models, forward({0.12, 0, 0})) == lamp);
    CHECK_FALSE(pick(world, models, forward({0.13, 0, 0})));
}


TEST_CASE_FIXTURE(Level, "a ray from inside a ball meets what is behind it") {
    Id lamp = place({0, 0, 0});
    light(lamp);
    CHECK_FALSE(pick(world, models, forward({0, 0, 0.1})));

    Id crate = place({0, 0, -3});
    mesh(crate, loaded("box.gltf", box()));
    CHECK(pick(world, models, forward({0, 0, 0.1})) == crate);
}


TEST_CASE_FIXTURE(Level, "nothing behind a ray's start is picked") {
    light(place({0, 0, 5}));
    mesh(place({0, 0, 8}), loaded("box.gltf", box()));

    CHECK_FALSE(pick(world, models, forward({0, 0, 0})));
}


TEST_CASE_FIXTURE(Level, "a light with a mesh is met by its triangles only") {
    Id lamp = place({0, 0, -4});
    light(lamp);
    mesh(lamp, loaded("box.gltf", box()));
    scale(lamp, {0.1, 0.1, 0.1});

    CHECK(pick(world, models, forward({0, 0, 0})) == lamp);

    // Outside the little box, which ends at 0.05, and inside what the ball would have been.
    CHECK_FALSE(pick(world, models, forward({0.1, 0, 0})));
}


TEST_CASE_FIXTURE(Level, "a mesh with an empty model is met by its ball") {
    Id empty = place({0, 0, -4});
    mesh(empty, {});

    CHECK(pick(world, models, forward({0.1, 0, 0})) == empty);
}


// The first ask for a model always gives nothing, as it's the ask that starts the import.
TEST_CASE_FIXTURE(Level, "a model still importing isn't picked, and is once it's in") {
    Id model = asset("box.gltf", box());
    Id crate = place({0, 0, -5});
    mesh(crate, model);

    CHECK_FALSE(pick(world, models, forward({0, 0, 0})));

    REQUIRE(models.wait(model).ok());
    CHECK(pick(world, models, forward({0, 0, 0})) == crate);
}


TEST_CASE_FIXTURE(Level, "an importing object's bounds are its ball") {
    Id crate = place({1, 2, 3});
    mesh(crate, asset("box.gltf", box()));
    scale(crate, {3, 3, 3});

    check(bounds(world, models, crate), {0.875, 1.875, 2.875}, {1.125, 2.125, 3.125});
}


TEST_CASE_FIXTURE(Level, "an object whose model won't import is picked by its stand-in") {
    Id crate = place({0, 0, -5});
    mesh(crate, broken());

    // The stand-in reaches 0.5 m either side of the origin, well past the ball's 0.125.
    CHECK(pick(world, models, forward({0.49, 0, 0})) == crate);
    CHECK_FALSE(pick(world, models, forward({0.51, 0, 0})));
}


TEST_CASE_FIXTURE(Level, "a turned stand-in is met where it has turned to") {
    Id crate = place({0, 0, -5});
    turn(crate, 45);
    mesh(crate, broken());

    // Seen from above, a 1 m square turned 45 degrees has its corners on the axes, half its
    // diagonal out, which is 0.5 * sqrt 2 = 0.707. It covers the spots whose distances from the
    // middle along X and along Z add up to no more than that.
    double corner = 0.5 * std::sqrt(2.0);

    // 0.4 and 0.4 add up to 0.8, so this is inside the square box and outside the turned one.
    CHECK_FALSE(pick(world, models, downward(0.4, -4.6)));

    // Past the square box's side at 0.5, and short of the turned one's corner.
    CHECK(pick(world, models, downward(0.6, -5)) == crate);
    CHECK_FALSE(pick(world, models, downward(0.72, -5)));

    check(bounds(world, models, crate), {-corner, -0.5, -5 - corner}, {corner, 0.5, -5 + corner});
}


TEST_CASE_FIXTURE(Level, "a stand-in is stretched along the object's own axis") {
    Id crate = place({0, 0, 0});
    turn(crate, 30);
    scale(crate, {4, 1, 1});
    mesh(crate, broken());

    // 4 m long, so it reaches 2 m along its own X, which points along (cos 30, 0, -sin 30).
    Vec3 own{std::sqrt(3.0) / 2, 0, -0.5};
    Vec3 inside = own * 1.9, past = own * 2.1;

    CHECK(pick(world, models, downward(inside.x, inside.z)) == crate);
    CHECK_FALSE(pick(world, models, downward(past.x, past.z)));
}


TEST_CASE_FIXTURE(Level, "a failed model's bounds are its stand-in, scaled with the object") {
    Id crate = place({1, 2, 3});
    scale(crate, {4, 2, 6});
    mesh(crate, broken());

    // Half of each scale either side of (1, 2, 3).
    check(bounds(world, models, crate), {-1, 1, 0}, {3, 3, 6});
}


TEST_CASE_FIXTURE(Level, "a mesh naming a model the project lacks is picked by the stand-in") {
    Id model = Id::make(Id::Kind::asset, random);
    REQUIRE_FALSE(models.wait(model).ok());
    Id crate = place({0, 0, -5});
    mesh(crate, model);

    CHECK(pick(world, models, forward({0.49, 0, 0})) == crate);
}


TEST_CASE_FIXTURE(Level, "a model whose next export is broken is still met by its old triangles") {
    Id model = loaded("table.gltf", table());
    Id legs = place({0, 0, 0});
    mesh(legs, model);

    std::ofstream(root / "project/models/table.gltf", std::ios::binary) << "not a model";
    models.changed(model);
    REQUIRE_FALSE(models.wait(model).ok());

    // A front leg, 0.9 m out, where the stand-in doesn't reach.
    CHECK(pick(world, models, forward({0.9, 0.5, 3})) == legs);
}


// The importer refuses such a number, but a bake read back from the cache isn't checked for one.
TEST_CASE_FIXTURE(Level, "a model whose box isn't a number is bounded by its ball") {
    Id model = asset("box.gltf", box());
    auto opened = Gltf::open(root / "project/models/box.gltf");
    REQUIRE(opened.ok());

    Model damaged = triangles({{-1, -1, 0}, {1, -1, 0}, {0, 1, 0}});
    damaged.box = {{-1, -1, 0}, {notANumber, 1, 0}};
    REQUIRE(cache.keep(opened.value().key(), pack(damaged)).ok());
    REQUIRE(models.wait(model).ok());

    Id crate = place({0, 0, -5});
    mesh(crate, model);

    check(bounds(world, models, crate), {-0.125, -0.125, -5.125}, {0.125, 0.125, -4.875});
}


TEST_CASE("indices left over after a part's last triangle are left alone") {
    // The first part has a good triangle off to the side and two indices more. Reading on from
    // those two would take the first of the next part's, and that triangle would cover the ray.
    std::vector<Vec3> corners{
        {9, -1, -2},  {11, -1, -2}, {10, 1, -2}, // the good triangle
        {-1, -1, -2}, {1, -1, -2},               // left over
        {0, 1, -2},   {5, 1, -2},   {5, 2, -2},  // the next part
    };
    Model model = triangles(corners);
    model.parts = {{0, 5, 0}, {5, 3, 0}};
    model.box = {{-1, -1, -2}, {11, 2, -2}};

    CHECK_FALSE(met(model, {}, forward({0, 0, 0})));
    CHECK(met(model, {}, forward({10, 0, 0})) == 2.0);
}


TEST_CASE("a triangle with a corner that isn't a number can't be met") {
    std::vector<Vec3> corners{
        {notANumber, -1, -2}, {1, -1, -2}, {0, 1, -2}, // in front, with the fault
        {-1, -1, -4},         {1, -1, -4}, {0, 1, -4}, // good, behind it
    };
    Model model = triangles(corners);

    // A box that's damaged too mustn't hide the good triangle.
    model.box = {{-1, -1, -4}, {notANumber, 1, -2}};

    CHECK(met(model, {}, forward({0, 0, 0})) == 4.0);
    CHECK_FALSE(met(model, {}, {{0, 0, 0}, {0, 0, 1}}));
}


TEST_CASE_FIXTURE(Level, "an object's bounds hold everything under it") {
    Id room = place({0, 0, 0});
    turn(room, 30);
    Id desk = place({4, 0, 0}, room);
    mesh(desk, loaded("box.gltf", box()));
    scale(desk, {2, 1, 1});
    Id lamp = place({1, 2, 0}, desk);
    light(lamp);

    // The desk is 2 by 1 by 1 m about (4 cos 30, 0, -4 sin 30). Turned, it reaches
    // cos 30 + 0.5 sin 30 = 1.116 along X and sin 30 + 0.5 cos 30 = 0.933 along Z.
    // The lamp's ball is about (6 cos 30, 2, -6 sin 30), as the desk's stretch carries it 2 m.
    double cosine = std::sqrt(3.0) / 2;

    check(bounds(world, models, desk), {4 * cosine - (cosine + 0.25), -0.5, -3 - 0.125},
          {6 * cosine + 0.125, 2.125, -2 + (0.5 + 0.5 * cosine)});
}


TEST_CASE_FIXTURE(Level, "bounds reach three levels down through a turned parent") {
    Id top = place({10, 0, 0});
    Id middle = place({0, 0, 0}, top);
    turn(middle, 30);
    place({4, 1, 0}, middle);

    // The two parents' balls are about (10, 0, 0), and the lowest one's about
    // (10 + 4 cos 30, 1, -4 sin 30).
    double reach = 10 + 4 * std::sqrt(3.0) / 2;
    check(bounds(world, models, top), {9.875, -0.125, -2.125}, {reach + 0.125, 1.125, 0.125});
}


TEST_CASE_FIXTURE(Level, "an empty world gives nothing to pick and no bounds") {
    CHECK_FALSE(pick(world, models, forward({0, 0, 0})));
    CHECK_THROWS(bounds(world, models, make()));
}
