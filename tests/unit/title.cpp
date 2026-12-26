// What each command is called, asked of a small world.
#include "command/title.h"
#include "core/random.h"
#include "describe/builtin.h"

#include <doctest/doctest.h>

#include <string>

using orrery::Command;
using orrery::Id;
using orrery::Json;

namespace {

// A lamp and a table, and two IDs that nothing has.
struct Named {
    orrery::Schema schema;
    orrery::Random ids{1};
    const Id lamp = Id::make(Id::Kind::object, ids), table = Id::make(Id::Kind::object, ids);
    const std::string gone = Id::make(Id::Kind::object, ids).text();
    const std::string prefab = Id::make(Id::Kind::prefab, ids).text();
    orrery::World world{schema};

    Named() {
        orrery::builtin(schema);
        REQUIRE(world.create(lamp, "Lamp").ok());
        REQUIRE(world.create(table, "Table").ok());
    }

    std::string called(const std::string& method, Json params) { return orrery::title({method, std::move(params), "remy"}, world); }

    std::string set(const std::string& path, Json value) {
        return called("object.set", Json::Map{{"id", lamp.text()}, {"path", path}, {"value", value}});
    }
};

} // namespace

TEST_CASE_FIXTURE(Named, "each kind of command has its title") {
    CHECK(set("transform.position", Json::List{1, 2, 3}) == "Move Lamp");
    CHECK(set("transform.rotation", Json::List{1, 2, 3}) == "Rotate Lamp");
    CHECK(set("transform.scale", Json::List{1, 2, 3}) == "Scale Lamp");
    CHECK(set("name", "Torch") == "Rename Lamp");
    CHECK(set("parent", table.text()) == "Move Lamp under Table");
    CHECK(set("parent", nullptr) == "Move Lamp to the top");
    CHECK(set("light.lumens", 450) == "Set Lamp light.lumens");

    CHECK(called("object.move", Json::Map{{"id", lamp.text()}, {"parent", table.text()}}) == "Move Lamp under Table");
    CHECK(called("object.move", Json::Map{{"id", lamp.text()}, {"parent", nullptr}}) == "Move Lamp to the top");

    CHECK(called("object.create", Json::Map{{"name", "Lamp"}}) == "Create Lamp");
    CHECK(called("object.delete", Json::Map{{"id", lamp.text()}}) == "Delete Lamp");

    const Json light = Json::Map{{"id", lamp.text()}, {"component", "light"}};
    CHECK(called("object.add", light) == "Add light to Lamp");
    CHECK(called("object.remove", light) == "Remove light from Lamp");

    CHECK(called("prefab.create", Json::Map{{"from", lamp.text()}}) == "Make a prefab of Lamp");
    // A prefab that appeared on disk is logged with its own name and no from.
    CHECK(called("prefab.create", Json::Map{{"id", prefab}, {"name", "Crate"}}) == "Make a prefab of Crate");

    CHECK(called("asset.add", Json::Map{{"file", "models/box.glb"}}) == "Add box.glb");
    CHECK(called("asset.add", Json::Map{{"file", "box.glb"}}) == "Add box.glb");
    CHECK(called("asset.remove", Json::Map{{"id", "a_222222222222"}}) == "Remove a model");

    CHECK(called("scene.create", Json::Map{{"name", "Hall"}}) == "Create scene Hall");
}

TEST_CASE_FIXTURE(Named, "a title cuts a long name at 40 characters and never through one") {
    const std::string forty(40, 'a');
    CHECK(called("object.create", Json::Map{{"name", forty}}) == "Create " + forty);
    CHECK(called("object.create", Json::Map{{"name", forty + "b"}}) == "Create " + forty + "...");

    // Three bytes each, so a count of bytes would stop partway into the fourteenth.
    std::string lamps;
    for (int each = 0; each < 40; each++) {
        lamps += "\xE7\x81\xAF";
    }

    world.rename(lamp, lamps);
    world.rename(table, lamps + "\xE7\x81\xAF");
    CHECK(set("parent", table.text()) == "Move " + lamps + " under " + lamps + "...");
}

TEST_CASE_FIXTURE(Named, "a title for an object that isn't there has its ID") {
    CHECK(called("object.delete", Json::Map{{"id", gone}}) == "Delete " + gone);
    CHECK(called("object.set", Json::Map{{"id", gone}, {"path", "name"}}) == "Rename " + gone);
    CHECK(set("parent", gone) == "Move Lamp under " + gone);
    CHECK(called("prefab.create", Json::Map{{"from", gone}}) == "Make a prefab of " + gone);
    CHECK(called("object.delete", Json::Map{{"id", "the lamp"}}) == "Delete the lamp");
    CHECK(called("object.delete", Json::Map{{"id", prefab}}) == "Delete " + prefab);

    // Params of the wrong kind, or none, are apply's to refuse.
    CHECK(called("object.delete", Json::Map{{"id", 7}}) == "Delete ");
    CHECK(called("object.set", Json::List{1}) == "Set  ");
    CHECK(called("object.create", nullptr) == "Create ");
    CHECK(set("parent", 7) == "Move Lamp under ");
}

TEST_CASE("a title for more than one object has their count where the name was") {
    const orrery::Wording parts{"Move ", "Lamp", " under Table"};

    CHECK(orrery::title(parts, 1) == "Move Lamp under Table");
    CHECK(orrery::title(parts, 3) == "Move 3 objects under Table");
}
