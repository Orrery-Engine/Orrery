// The sample room that stage 1's pictures are of: that it loads whole, and that its files
// are laid out as the engine writes them.

#include "asset/gltf.h"
#include "core/maths.h"
#include "describe/builtin.h"
#include "project/validate.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <string>

using orrery::Model;
using orrery::Project;
using orrery::Vec3;
namespace files = std::filesystem;


namespace {

// The room and what it takes to read it.
struct Room {
    files::path root = files::path(__FILE__).parent_path().parent_path().parent_path();
    files::path folder = root / "samples" / "room";
    orrery::Schema schema;
    orrery::Migrations migrations;

    Room() { orrery::builtin(schema); }

    // The project, opened.
    Project project() const {
        auto opened = Project::open(folder);
        REQUIRE(opened.ok());

        return opened.value();
    }

    // One of the room's models as the engine bakes it.
    Model model(const char* name) const {
        auto made = orrery::import(folder / "models" / name);
        REQUIRE(made.ok());

        return made.value();
    }
};

} // namespace


static Vec3 spot(const float (&three)[3]) { return {three[0], three[1], three[2]}; }


TEST_CASE_FIXTURE(Room, "samples/room has no problems") {
    auto problems = orrery::validate(project(), schema, migrations);

    for (const auto& problem : problems) {
        FAIL_CHECK(problem.file, " ", problem.code, " ", problem.path, " ", problem.detail);
    }
    CHECK(problems.empty());
}


TEST_CASE_FIXTURE(Room, "the room has nine objects, six meshes of the box and the Crate's own") {
    auto opened = project();

    std::string box;
    std::string crate;
    for (const auto& asset : opened.assets(migrations)) {
        if (asset.file == "models/box.gltf") {
            box = asset.id.text();
        }

        if (asset.file == "models/crate.gltf") {
            crate = asset.id.text();
        }
    }
    REQUIRE_FALSE(box.empty());
    REQUIRE_FALSE(crate.empty());

    auto scenes = opened.scenes(migrations);
    REQUIRE(scenes.size() == 1);
    CHECK(scenes[0].name == "Room");

    auto records = opened.read(scenes[0].id, schema, migrations);
    REQUIRE(records.ok());

    int boxes = 0;
    std::vector<std::string> crated;
    for (const auto& record : records.value()) {
        if (!record.components.contains("mesh")) {
            continue;
        }

        auto model = record.components.at("mesh")["model"].asText();
        if (model == box) {
            boxes++;
        }

        if (model == crate) {
            crated.push_back(record.name);
        }
    }

    CHECK(records.value().size() == 9);
    CHECK(boxes == 6);
    CHECK(crated == std::vector<std::string>{"Crate"});
}


TEST_CASE_FIXTURE(Room, "the crate's surface points at its picture") {
    Model crate = model("crate.gltf");

    REQUIRE(crate.surfaces.size() == 1);
    CHECK(crate.surfaces[0].maps.colour == 0);
    CHECK(crate.surfaces[0].metal == 0);
    CHECK(crate.surfaces[0].rough == 1);
    CHECK(std::ranges::all_of(crate.surfaces[0].colour, [](float each) { return each == 1; }));

    REQUIRE(crate.pictures.size() == 1);
    const auto& picture = crate.pictures[0];
    REQUIRE(picture.width == 4);
    REQUIRE(picture.height == 4);

    // White and mid grey squares by turns, with white at the top left.
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            CAPTURE(x);
            CAPTURE(y);
            uint8_t shade = (x + y) % 2 == 0 ? 255 : 128;
            const uint8_t* pixel = &picture.pixels[size_t(y * 4 + x) * 4];

            CHECK(pixel[0] == shade);
            CHECK(pixel[1] == shade);
            CHECK(pixel[2] == shade);
            CHECK(pixel[3] == 255);
        }
    }
}


TEST_CASE_FIXTURE(Room, "the crate is the box's shape, corner for corner") {
    Model crate = model("crate.gltf");
    Model box = model("box.gltf");

    REQUIRE(crate.vertices.size() == box.vertices.size());
    for (size_t at = 0; at < box.vertices.size(); at++) {
        CAPTURE(at);
        CHECK(spot(crate.vertices[at].position) == spot(box.vertices[at].position));
        CHECK(spot(crate.vertices[at].normal) == spot(box.vertices[at].normal));
    }

    CHECK(crate.indices == box.indices);
}


TEST_CASE_FIXTURE(Room, "each face of the crate has the picture upright and not mirrored") {
    Model crate = model("crate.gltf");
    REQUIRE(crate.indices.size() == 36);

    for (size_t at = 0; at < crate.indices.size(); at += 3) {
        CAPTURE(at);
        const auto& a = crate.vertices[crate.indices[at]];
        const auto& b = crate.vertices[crate.indices[at + 1]];
        const auto& c = crate.vertices[crate.indices[at + 2]];

        // The corners go anticlockwise seen from outside.
        Vec3 first = spot(b.position) - spot(a.position);
        Vec3 second = spot(c.position) - spot(a.position);
        Vec3 face = orrery::cross(first, second);
        CHECK(orrery::dot(face, spot(a.normal)) > 0);

        // The second coordinate counts downward, so unmirrored they turn the other way. Half a
        // square picture each, so the face has the whole of it once.
        float along = (b.uv[0] - a.uv[0]) * (c.uv[1] - a.uv[1]);
        float back = (b.uv[1] - a.uv[1]) * (c.uv[0] - a.uv[0]);
        float turn = along - back;
        CHECK(turn == -1);

        for (const auto* one : {&a, &b, &c}) {
            CHECK((one->uv[0] == 0 || one->uv[0] == 1));
            CHECK((one->uv[1] == 0 || one->uv[1] == 1));

            // The top and bottom faces have no higher corner to tell by.
            for (const auto* other : {&a, &b, &c}) {
                if (a.normal[1] == 0 && one->position[1] > other->position[1]) {
                    CHECK(one->uv[1] < other->uv[1]);
                }
            }
        }
    }
}


TEST_CASE_FIXTURE(Room, "the room's files are as the engine writes them") {
    auto opened = project();

    // Objects go through their own reader and writer, which also leave out a written-out default.
    int objects = 0;
    for (const auto& scene : opened.scenes(migrations)) {
        auto listed = opened.objects(scene.id);
        REQUIRE(listed.ok());

        for (const auto& file : listed.value().files) {
            CAPTURE(file.generic_string());

            auto held = opened.text(file);
            REQUIRE(held.ok());

            auto record = orrery::readObject(held.value(), schema, migrations);
            REQUIRE(record.ok());

            CHECK(orrery::writeObject(record.value()) == held.value());
            objects++;
        }
    }
    CHECK(objects == 9);

    int others = 0;
    for (const auto& document : opened.contents().documents) {
        CAPTURE(document.file.generic_string());

        auto held = opened.text(document.file);
        REQUIRE(held.ok());

        auto value = orrery::parse(held.value());
        REQUIRE(value.ok());

        CHECK(orrery::write(value.value()) == held.value());
        others++;
    }
    // project.json, the simulation settings, the two models' small files and scene.json.
    CHECK(others == 5);
}
