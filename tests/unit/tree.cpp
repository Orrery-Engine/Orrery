#include "editor/tree.h"
#include "describe/builtin.h"
#include "project/files.h"
#include "project/prefab.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::editor;

namespace {

struct Scene {
    Schema schema;
    Random random{31};
    World world{schema};

    Scene() { builtin(schema); }

    Id make() { return Id::make(Id::Kind::object, random); }

    // A new object under the parent or at the top.
    Id add(const std::string& name, Id parent = {}) {
        Id id = make();
        REQUIRE(world.create(id, name, parent).ok());
        return id;
    }

    // A new object at the top with these components.
    Id with(const std::string& name, const std::vector<std::string>& components) {
        Id id = add(name);
        for (const auto& component : components) {
            REQUIRE(world.add(id, component).ok());
        }
        return id;
    }
};

} // namespace


// Each row's name, set in by two spaces for each level of depth.
static std::vector<std::string> outline(const std::vector<Row>& listed) {
    std::vector<std::string> lines;

    for (const auto& row : listed) {
        lines.push_back(std::string(2 * row.depth, ' ') + row.name);
    }

    return lines;
}


// The one row for this object.
static Row row(const std::vector<Row>& listed, Id id) {
    auto found = std::ranges::find(listed, id, &Row::id);
    REQUIRE(found != listed.end());
    return *found;
}


using Lines = std::vector<std::string>;


TEST_CASE_FIXTURE(Scene, "a scene's rows come parents first and by name") {
    Id table = add("Table");
    add("Floor");
    add("Top", table);
    add("Lamp");
    add("Camera");
    add("Back wall");
    Id leg = add("Leg", table);
    add("Crate");
    add("Ceiling");
    add("Foot", leg);

    auto listed = rows(world, {}, "");

    // The top level, then what is under the table.
    Lines expected{"Back wall", "Camera", "Ceiling", "Crate", "Floor", "Lamp", "Table"};
    expected.insert(expected.end(), {"  Leg", "    Foot", "  Top"});
    REQUIRE(outline(listed) == expected);
    CHECK(row(listed, table).holds);
    CHECK_FALSE(row(listed, table).shut);
    CHECK_FALSE(row(listed, listed[0].id).holds);
}


TEST_CASE_FIXTURE(Scene, "two objects of one name keep the same order every time") {
    Id first = make();
    Id second = make();
    Id lower = std::min(first, second);
    Id higher = std::max(first, second);
    REQUIRE(world.create(higher, "Lamp").ok());
    REQUIRE(world.create(lower, "Lamp").ok());

    auto listed = rows(world, {}, "");

    REQUIRE(listed.size() == 2);
    CHECK(listed[0].id == lower);
    CHECK(listed[1].id == higher);
}


TEST_CASE_FIXTURE(Scene, "a crowd of one name, in either case, is listed by ID") {
    // A small or orderly group comes out of a sort by name alone still in ID order. It takes a
    // large one with other names through it to show that the IDs are compared.
    std::vector<Id> lamps;
    for (int each = 0; each < 100; each++) {
        lamps.push_back(add(each % 2 ? "Lamp" : "lamp"));
        add(each % 3 ? "Chair" : "Table");
    }
    std::ranges::sort(lamps);

    std::vector<Id> listed;
    for (const auto& found : rows(world, {}, "lamp")) {
        listed.push_back(found.id);
    }

    CHECK(listed == lamps);
}


TEST_CASE_FIXTURE(Scene, "names go by their letters whatever their case") {
    add("Banana");
    add("apple");
    add("cherry");
    add("Zebra");
    add("_hidden");

    // An underscore sits between the capitals and the small letters, so it shows which way the
    // letters were turned.
    CHECK(outline(rows(world, {}, "")) == Lines{"_hidden", "apple", "Banana", "cherry", "Zebra"});
}


TEST_CASE_FIXTURE(Scene, "a name in another alphabet comes through whole and can be found") {
    // Greek "lampa" and a small e with an acute accent, both beyond ASCII.
    std::string greek = "\xce\x9b\xce\xac\xce\xbc\xcf\x80\xce\xb1";
    std::string accented = "\xc3\xa9t\xc3\xa9";
    add(greek);
    add(accented);
    add("zebra");

    // As bytes, c3 comes before ce, and both after every ASCII letter.
    CHECK(outline(rows(world, {}, "")) == Lines{"zebra", accented, greek});
    CHECK(outline(rows(world, {}, "\xce\xbc\xcf\x80")) == Lines{greek});
}


TEST_CASE_FIXTURE(Scene, "a shut row hides what is under it and says it holds something") {
    Id table = add("Table");
    Id lamp = add("Lamp", table);
    add("Shade", lamp);
    add("Wall");

    auto listed = rows(world, {table}, "");

    CHECK(outline(listed) == Lines{"Table", "Wall"});
    CHECK(row(listed, table).holds);
    CHECK(row(listed, table).shut);
}


TEST_CASE_FIXTURE(Scene, "a shut row inside a shut row stays shut when the outer one opens") {
    Id table = add("Table");
    Id lamp = add("Lamp", table);
    add("Shade", lamp);

    CHECK(outline(rows(world, {table, lamp}, "")) == Lines{"Table"});

    auto opened = rows(world, {lamp}, "");

    CHECK(outline(opened) == Lines{"Table", "  Lamp"});
    CHECK(row(opened, lamp).shut);
}


TEST_CASE_FIXTURE(Scene, "a row that holds nothing is never shut") {
    Id wall = add("Wall");
    Id gone = add("Gone");
    world.destroy(gone);

    auto listed = rows(world, {wall, gone}, "");

    REQUIRE(outline(listed) == Lines{"Wall"});
    CHECK_FALSE(listed[0].holds);
    CHECK_FALSE(listed[0].shut);
}


TEST_CASE_FIXTURE(Scene, "finding lam keeps the Lamp and what it sits under") {
    Id room = add("Room");
    Id table = add("Table", room);
    Id lamp = add("Lamp", table);
    add("Bulb", lamp);
    add("Cup", table);
    add("Wall", room);
    add("Floor");

    auto listed = rows(world, {}, "lam");

    CHECK(outline(listed) == Lines{"Room", "  Table", "    Lamp"});
    // The bulb isn't listed, and the lamp still holds it.
    CHECK(row(listed, lamp).holds);
    CHECK_FALSE(row(listed, lamp).shut);
}


TEST_CASE_FIXTURE(Scene, "finding reaches inside a shut row and lists nothing as shut") {
    Id table = add("Table");
    Id lamp = add("Lamp", table);
    add("Lampshade", lamp);

    auto listed = rows(world, {table, lamp}, "lamp");

    CHECK(outline(listed) == Lines{"Table", "  Lamp", "    Lampshade"});
    CHECK_FALSE(row(listed, table).shut);
    CHECK_FALSE(row(listed, lamp).shut);
}


TEST_CASE_FIXTURE(Scene, "finding takes capitals and small letters as the same") {
    add("lamp");
    add("DESK LAMP");
    add("Wall");

    CHECK(outline(rows(world, {}, "LaMp")) == Lines{"DESK LAMP", "lamp"});
}


TEST_CASE_FIXTURE(Scene, "finding matches the text as typed, spaces and all") {
    add("Desk lamp");
    add("Lamp");

    CHECK(outline(rows(world, {}, " lamp")) == Lines{"Desk lamp"});
}


TEST_CASE_FIXTURE(Scene, "each row's icon says what its object is") {
    Id empty = add("Empty");
    Id placed = with("Placed", {"transform"});
    Id point = with("Point", {"light"});
    Id spot = with("Spot", {"light"});
    Id sun = with("Sun", {"light"});
    Id eye = with("Eye", {"camera"});
    Id box = with("Box", {"mesh"});
    Id shaded = with("Shaded", {"mesh", "light"});
    Id shadedSun = with("Shaded sun", {"mesh", "light"});
    Id torch = with("Torch", {"camera", "light"});
    Id prop = with("Prop", {"mesh", "camera"});
    REQUIRE(world.set(spot, "light", "kind", "spot").ok());
    REQUIRE(world.set(sun, "light", "kind", "sun").ok());
    REQUIRE(world.set(shadedSun, "light", "kind", "sun").ok());

    auto listed = rows(world, {}, "");

    CHECK(row(listed, empty).icon == "folder-simple");
    CHECK(row(listed, placed).icon == "folder-simple");
    CHECK(row(listed, point).icon == "lightbulb");
    CHECK(row(listed, spot).icon == "lightbulb");
    CHECK(row(listed, sun).icon == "sun");
    CHECK(row(listed, eye).icon == "video-camera");
    CHECK(row(listed, box).icon == "cube");
    CHECK(row(listed, shaded).icon == "lightbulb");
    CHECK(row(listed, shadedSun).icon == "sun");
    CHECK(row(listed, torch).icon == "lightbulb");
    CHECK(row(listed, prop).icon == "video-camera");
}


TEST_CASE_FIXTURE(Scene, "an empty scene and a find that matches nothing give no rows") {
    CHECK(rows(world, {}, "").empty());
    CHECK(rows(world, {}, "lamp").empty());

    add("Wall");

    CHECK(rows(world, {}, "lamp").empty());
}


TEST_CASE_FIXTURE(Scene, "a prefab's instance lists its inner objects") {
    Id root = make();
    Id shade = make();
    Id bulb = make();
    Prefab prefab{Id::parse("p_4n8t1v6w2y5z").value(), "Lamp", root, {}};
    prefab.objects[root] = {root, "Lamp", {}};
    prefab.objects[shade] = {shade, "Shade", root};
    prefab.objects[bulb] = {bulb, "Bulb", shade};

    Record instance{make(), "Reading lamp", {}, prefab.id, Json::Map()};
    REQUIRE(place(world, prefab, instance).ok());

    auto listed = rows(world, {}, "");

    REQUIRE(outline(listed) == Lines{"Reading lamp", "  Shade", "    Bulb"});
    CHECK(listed[2].id == derive(instance.id, bulb));
}


TEST_CASE_FIXTURE(Scene, "records with a parent gone or in a loop never become rows") {
    Record floor{make(), "Floor"};
    Record rug{make(), "Rug", floor.id};
    Record orphan{make(), "Orphan", make()};
    Record underOrphan{make(), "Under the orphan", orphan.id};
    Record first{make(), "First of the loop"};
    Record second{make(), "Second of the loop", first.id};
    first.parent = second.id;

    // Put in the way loading a scene does it.
    Lines refused;
    for (const auto& record : ordered({first, underOrphan, rug, second, orphan, floor})) {
        if (!put(world, record).ok()) {
            refused.push_back(record.name);
        }
    }

    CHECK(outline(rows(world, {}, "")) == Lines{"Floor", "  Rug"});
    CHECK(outline(rows(world, {}, "of")).empty());

    std::ranges::sort(refused);
    Lines expected{"First of the loop", "Orphan", "Second of the loop", "Under the orphan"};
    CHECK(refused == expected);
}


TEST_CASE_FIXTURE(Scene, "ten thousand rows are listed") {
    // A hundred groups of ninety-nine, made from the last name to the first.
    for (int group = 99; group >= 0; group--) {
        Id holder = add("Group " + std::to_string(100 + group));
        for (int item = 98; item >= 0; item--) {
            add("Item " + std::to_string(100 + item), holder);
        }
    }

    auto listed = rows(world, {}, "");

    REQUIRE(listed.size() == 10000);
    CHECK(listed[0].name == "Group 100");
    CHECK(listed[1].name == "Item 100");
    CHECK(listed[1].depth == 1);
    CHECK(listed[100].name == "Group 101");
    CHECK(listed[9999].name == "Item 198");
    CHECK(listed[9999].depth == 1);
}


TEST_CASE("a broken test turns CI red") {
    CHECK(false);
}
