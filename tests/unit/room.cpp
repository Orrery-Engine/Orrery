// The sample room that stage 1's pictures are of: that it loads whole, and that its files
// are laid out as the engine writes them.

#include "describe/builtin.h"
#include "project/validate.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <string>

using orrery::Project;
namespace files = std::filesystem;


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
};


TEST_CASE_FIXTURE(Room, "samples/room has no problems") {
    auto problems = orrery::validate(project(), schema, migrations);

    for (const auto& problem : problems) {
        FAIL_CHECK(problem.file, " ", problem.code, " ", problem.path, " ", problem.detail);
    }
    CHECK(problems.empty());
}


TEST_CASE_FIXTURE(Room, "the room has nine objects, and seven of them are meshes of one model") {
    auto opened = project();

    std::string box;
    for (const auto& asset : opened.assets(migrations)) {
        if (asset.file == "models/box.gltf") {
            box = asset.id.text();
        }
    }
    REQUIRE_FALSE(box.empty());

    auto scenes = opened.scenes(migrations);
    REQUIRE(scenes.size() == 1);
    CHECK(scenes[0].name == "Room");

    auto records = opened.read(scenes[0].id, schema, migrations);
    REQUIRE(records.ok());

    int boxes = 0;
    for (const auto& record : records.value()) {
        bool meshed = record.components.contains("mesh");
        if (meshed && record.components.at("mesh")["model"].asText() == box) {
            boxes++;
        }
    }

    CHECK(records.value().size() == 9);
    CHECK(boxes == 7);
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
    // project.json, the simulation settings, the box's small file and scene.json.
    CHECK(others == 4);
}
