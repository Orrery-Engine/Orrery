#include "world/world.h"
#include "describe/builtin.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct Fixture {
    orrery::Schema schema;
    orrery::Random random{7};
    Fixture() { orrery::builtin(schema); }
    orrery::Id fresh() { return orrery::Id::make(orrery::Id::Kind::object, random); }
};

TEST_CASE_FIXTURE(Fixture, "destroying an object destroys everything under it") {
    orrery::World world(schema);
    auto room = fresh(), lamp = fresh(), bulb = fresh();
    world.create(room, "Room");
    world.create(lamp, "Lamp", room);
    world.create(bulb, "Bulb", lamp);
    CHECK(world.destroy(lamp).size() == 2);
    CHECK(world.has(room));
    CHECK_FALSE(world.has(bulb));
}

TEST_CASE_FIXTURE(Fixture, "an object can't be put under itself or its own child") {
    orrery::World world(schema);
    auto lamp = fresh(), bulb = fresh();
    world.create(lamp, "Lamp");
    world.create(bulb, "Bulb", lamp);
    CHECK(world.reparent(lamp, bulb).error().code == "cycle");
    CHECK(world.reparent(lamp, lamp).error().code == "cycle");
}

TEST_CASE_FIXTURE(Fixture, "creating an object with an ID in use is refused") {
    orrery::World world(schema);
    auto lamp = fresh();
    world.create(lamp, "Lamp");
    CHECK(world.create(lamp, "Again").error().code == "taken");
}

TEST_CASE_FIXTURE(Fixture, "a field reads back as its default until it is set") {
    orrery::World world(schema);
    auto lamp = fresh();
    world.create(lamp, "Lamp");
    world.add(lamp, "light");
    CHECK(world.get(lamp, "light", "lumens").value() == orrery::Json(800.0));
    world.set(lamp, "light", "lumens", orrery::Json(450.0));
    CHECK(world.edit<orrery::Light>(lamp)->lumens == 450.0);
    CHECK(world.get(lamp, "light", "mass").error().code == "unknown");
}

TEST_CASE_FIXTURE(Fixture, "two worlds with the same objects hash the same whatever the build order") {
    orrery::World first(schema), second(schema);
    auto lamp = fresh(), door = fresh();
    first.create(lamp, "Lamp");
    first.create(door, "Door");
    second.create(door, "Door");
    second.create(lamp, "Lamp");
    CHECK(orrery::hash(first) == orrery::hash(second));
    second.rename(door, "Gate");
    CHECK(orrery::hash(first) != orrery::hash(second));
}

TEST_CASE_FIXTURE(Fixture, "ten thousand objects list in ID order") {
    orrery::World world(schema);
    for (int each = 0; each < 10000; each++) world.create(fresh(), "Thing");
    auto all = world.all();
    CHECK(all.size() == 10000);
    CHECK(std::is_sorted(all.begin(), all.end()));
}

TEST_CASE_FIXTURE(Fixture, "moving and destroying objects shows in parents, children and count") {
    orrery::World world(schema);
    auto room = fresh(), hall = fresh(), lamp = fresh(), bulb = fresh();
    world.create(room, "Room");
    world.create(hall, "Hall");
    world.create(lamp, "Lamp", room);
    world.create(bulb, "Lamp", room); // two siblings can share a name

    CHECK(world.name(lamp) == world.name(bulb));
    auto both = std::vector{lamp, bulb};
    std::ranges::sort(both);
    CHECK(world.children(room) == both);

    REQUIRE(world.reparent(lamp, hall).ok());
    CHECK(world.parent(lamp) == hall);
    CHECK(world.children(room) == std::vector{bulb});
    REQUIRE(world.reparent(lamp, {}).ok());
    CHECK_FALSE(world.parent(lamp));
    CHECK(world.children(hall).empty());

    REQUIRE(world.reparent(lamp, bulb).ok());
    auto gone = std::vector{room, bulb, lamp};
    std::ranges::sort(gone);
    CHECK(world.destroy(room) == gone);
    CHECK(world.all() == std::vector{hall});
    CHECK(world.count() == 1);
}

TEST_CASE_FIXTURE(Fixture, "each refusal carries its code, path and the ID it is about") {
    orrery::World world(schema);
    auto lamp = fresh(), bulb = fresh(), nobody = fresh();
    world.create(lamp, "Lamp");
    world.create(bulb, "Bulb", lamp);
    world.add(lamp, "light");

    auto refused = [](const auto& outcome, const char* code, const char* path, orrery::Id about = {}) {
        REQUIRE_FALSE(outcome.ok());
        CHECK(outcome.error().code == code);
        CHECK(outcome.error().path == path);
        CHECK_FALSE(outcome.error().detail.empty());
        CHECK(outcome.error().got == (about ? about.text() : ""));
    };
    refused(world.create(lamp, "Again"), "taken", "id", lamp);
    refused(world.create(fresh(), "Lost", nobody), "notFound", "parent", nobody);
    refused(world.reparent(nobody, lamp), "notFound", "id", nobody);
    refused(world.reparent(lamp, nobody), "notFound", "parent", nobody);
    refused(world.reparent(lamp, bulb), "cycle", "parent", bulb);
    refused(world.add(nobody, "light"), "notFound", "id", nobody);
    refused(world.add(lamp, "wings"), "unknown", "wings");
    refused(world.add(lamp, "light"), "taken", "light", lamp);
    refused(world.remove(nobody, "light"), "notFound", "id", nobody);
    refused(world.remove(lamp, "wings"), "unknown", "wings");
    refused(world.remove(bulb, "light"), "notFound", "light", bulb);
    refused(world.get(nobody, "light", "lumens"), "notFound", "id", nobody);
    refused(world.get(lamp, "wings", "span"), "unknown", "wings.span");
    refused(world.get(lamp, "light", "mass"), "unknown", "light.mass");
    refused(world.get(bulb, "light", "lumens"), "notFound", "light.lumens", bulb);
    refused(world.set(nobody, "light", "lumens", 1.0), "notFound", "id", nobody);
    refused(world.set(lamp, "light", "mass", 1.0), "unknown", "light.mass");
    refused(world.set(bulb, "light", "lumens", 1.0), "notFound", "light.lumens", bulb);
    CHECK(world.count() == 2);
}

TEST_CASE_FIXTURE(Fixture, "asking about an object that isn't there throws where no error can be returned") {
    orrery::World world(schema);
    auto nobody = fresh();
    CHECK_THROWS_AS(world.name(nobody), std::out_of_range);
    CHECK_THROWS_AS(world.rename(nobody, "Lamp"), std::out_of_range);
    CHECK_THROWS_AS(world.parent(nobody), std::out_of_range);
    CHECK_THROWS_AS(world.components(nobody), std::out_of_range);
    CHECK_THROWS_AS(world.children(nobody), std::out_of_range);
    CHECK_THROWS_AS(world.destroy(nobody), std::out_of_range);
    CHECK_THROWS_AS(world.copy(nobody), std::out_of_range);
}

TEST_CASE_FIXTURE(Fixture, "typed access gives nothing when the object or component is absent") {
    orrery::World world(schema);
    auto lamp = fresh();
    world.create(lamp, "Lamp");
    struct Unregistered {};
    CHECK(world.edit<orrery::Light>(lamp) == nullptr);
    CHECK(world.edit<Unregistered>(lamp) == nullptr);
    CHECK(world.edit<orrery::Light>(fresh()) == nullptr);
    world.add(lamp, "light");
    CHECK(world.edit<orrery::Light>(lamp) != nullptr);
    REQUIRE(world.remove(lamp, "light").ok());
    CHECK(world.edit<orrery::Light>(lamp) == nullptr);
    CHECK(world.components(lamp).empty());
}

// Counts itself so that a test can tell whether every value made inside flecs was also destroyed.
struct Note {
    static inline int made = 0, gone = 0;
    std::string text = "longer than fifteen characters, so it is on the heap";
    Note() { made++; }
    Note(const Note& other) : text(other.text) { made++; }
    Note(Note&& other) noexcept : text(std::move(other.text)) { made++; }
    Note& operator=(Note&&) noexcept = default;
    ~Note() { gone++; }
};

TEST_CASE_FIXTURE(Fixture, "a text component survives its object moving around and is destroyed once") {
    schema.add<Note>("note", "", {orrery::field("text", &Note::text)});
    Note::made = Note::gone = 0;
    const std::string written = "a second long string that also has to live on the heap";
    {
        // Added after the world was made, as a runner's sample components are.
        orrery::World world(schema);
        auto first = fresh(), kept = fresh(), last = fresh();
        for (auto id : {first, kept, last}) {
            world.create(id, "Sign");
            world.add(id, "note");
        }
        world.set(kept, "note", "text", written);

        world.add(kept, "light");
        world.add(kept, "transform");
        world.remove(kept, "light");
        world.destroy(first);
        world.reparent(kept, last);
        CHECK(world.get(kept, "note", "text").value() == orrery::Json(written));
        world.remove(last, "note");
    }
    CHECK(Note::made > 0);
    CHECK(Note::made == Note::gone);
}

struct Late {
    int count = 3;
};

TEST_CASE_FIXTURE(Fixture, "a component registered after the world was made can be used") {
    orrery::World world(schema);
    auto lamp = fresh();
    world.create(lamp, "Lamp");
    schema.add<Late>("late", "", {orrery::field("count", &Late::count)});
    REQUIRE(world.add(lamp, "late").ok());
    CHECK(world.get(lamp, "late", "count").value() == orrery::Json(3));
    CHECK(world.components(lamp) == std::vector<std::string>{"late"});
}

TEST_CASE_FIXTURE(Fixture, "parents, component order and destroyed objects leave the hash alone") {
    orrery::World first(schema), second(schema);
    auto room = fresh(), lamp = fresh(), passing = fresh();

    first.create(room, "Room");
    first.create(lamp, "Lamp", room);
    first.add(lamp, "light");
    first.add(lamp, "transform");

    second.create(passing, "Passing");
    second.add(passing, "transform");
    second.create(lamp, "Lamp");
    second.add(lamp, "transform");
    second.add(lamp, "light");
    second.create(room, "Room", passing);
    second.reparent(lamp, room);
    second.reparent(room, {});
    second.destroy(passing);

    CHECK(second.components(lamp) == std::vector<std::string>{"light", "transform"});
    CHECK(orrery::hash(first) == orrery::hash(second));
    second.reparent(lamp, {});
    CHECK(orrery::hash(first) != orrery::hash(second));
}

TEST_CASE_FIXTURE(Fixture, "the same object under another ID hashes differently") {
    orrery::World first(schema), second(schema);
    first.create(fresh(), "Lamp");
    second.create(fresh(), "Lamp");
    CHECK(orrery::hash(first) != orrery::hash(second));
}

struct Aim {
    orrery::Id target;
};

TEST_CASE_FIXTURE(Fixture, "whatever a system leaves in memory hashes without throwing") {
    schema.add<Aim>("aim", "", {orrery::field("target", &Aim::target)});
    orrery::World world(schema);
    auto lamp = fresh();
    world.create(lamp, "Lamp");
    world.add(lamp, "light");
    world.add(lamp, "transform");
    world.add(lamp, "aim");
    auto healthy = orrery::hash(world);

    constexpr double nan = std::numeric_limits<double>::quiet_NaN(), infinity = std::numeric_limits<double>::infinity();
    auto spoiled = [&](auto&& spoil) {
        orrery::Light light = *world.edit<orrery::Light>(lamp);
        orrery::Transform transform = *world.edit<orrery::Transform>(lamp);
        spoil();
        uint64_t once = 0, twice = 0;
        CHECK_NOTHROW(once = orrery::hash(world));
        CHECK_NOTHROW(twice = orrery::hash(world));
        CHECK(once == twice);
        CHECK(once != healthy);
        *world.edit<orrery::Light>(lamp) = light;
        *world.edit<orrery::Transform>(lamp) = transform;
        world.edit<Aim>(lamp)->target = {};
        return once;
    };

    auto notANumber = spoiled([&] { world.edit<orrery::Light>(lamp)->lumens = nan; });
    auto above = spoiled([&] { world.edit<orrery::Light>(lamp)->lumens = infinity; });
    auto below = spoiled([&] { world.edit<orrery::Light>(lamp)->lumens = -infinity; });
    CHECK(notANumber != above);
    CHECK(above != below);
    spoiled([&] { world.edit<orrery::Transform>(lamp)->position[1] = nan; });
    auto seven = spoiled([&] { world.edit<orrery::Light>(lamp)->kind = 7; });
    CHECK(seven != spoiled([&] { world.edit<orrery::Light>(lamp)->kind = 8; }));
    // The top four bits of an ID pick its letter, and there are only three.
    spoiled([&] { world.edit<Aim>(lamp)->target.bits = ~uint64_t{0}; });

    CHECK(orrery::hash(world) == healthy);
}

// Objects each under the one before, so the one at index 0 is at level 1.
static std::vector<orrery::Id> chain(orrery::World& world, Fixture& fixture, int length) {
    std::vector<orrery::Id> made;
    for (int each = 0; each < length; each++) {
        auto id = fixture.fresh();
        REQUIRE(world.create(id, "Link", each ? made.back() : orrery::Id{}).ok());
        made.push_back(id);
    }
    return made;
}

TEST_CASE_FIXTURE(Fixture, "a hundred levels can be created and the next is refused") {
    orrery::World world(schema);
    auto links = chain(world, *this, 100);
    auto refused = world.create(fresh(), "Deeper", links.back());
    REQUIRE_FALSE(refused.ok());
    CHECK(refused.error().code == "range");
    CHECK(refused.error().path == "parent");
    CHECK(refused.error().got == links.back().text());
    CHECK(refused.error().detail == "Objects can only sit 100 levels deep. Put it higher up.");
    CHECK(refused.error().want == "at most 100 levels");
    CHECK(world.count() == 100);
}

TEST_CASE_FIXTURE(Fixture, "a move is refused when the deepest object under it would pass a hundred levels") {
    orrery::World world(schema);
    auto links = chain(world, *this, 100);
    // Three levels on one side and two on the other, both ways round, so that neither the first child nor the last will do.
    for (bool deepFirst : {true, false}) {
        auto top = fresh(), one = fresh(), two = fresh(), bottom = fresh();
        world.create(top, "Top");
        world.create(one, "One", top);
        world.create(two, "Two", top);
        world.create(bottom, "Bottom", (one < two) == deepFirst ? one : two);

        auto refused = world.reparent(top, links[97]);
        REQUIRE_FALSE(refused.ok());
        CHECK(refused.error().code == "range");
        CHECK(refused.error().path == "parent");
        CHECK_FALSE(world.parent(top));

        CHECK(world.reparent(top, links[96]).ok());
        world.destroy(top);
    }
}

TEST_CASE_FIXTURE(Fixture, "a move that would make a loop says cycle even when it is also too deep") {
    orrery::World world(schema);
    auto links = chain(world, *this, 100);
    CHECK(world.reparent(links.front(), links.back()).error().code == "cycle");
}

TEST_CASE_FIXTURE(Fixture, "a component can be read from a world that can't be changed") {
    orrery::World world(schema);
    auto lamp = fresh(), bare = fresh();
    world.create(lamp, "Lamp");
    world.create(bare, "Bare");
    world.add(lamp, "light");
    world.set(lamp, "light", "lumens", orrery::Json(450.0));

    const orrery::World& unchanging = world;
    const orrery::Light* light = unchanging.read<orrery::Light>(lamp);
    REQUIRE(light);
    CHECK(light->lumens == 450.0);
    CHECK_FALSE(unchanging.read<orrery::Light>(bare));
    CHECK_FALSE(unchanging.read<orrery::Light>(fresh()));
}


// A parent and child with the awkward cases: a name with quotes and another alphabet, components
// left at their defaults, an asset's ID, and numbers no file can hold.
static void awkward(orrery::World& world) {
    auto room = orrery::Id::parse("e_2b8d1x0c9k3m").value();
    auto lamp = orrery::Id::parse("e_7f3k2m9q4d1x").value();

    world.create(room, "Room");
    world.create(lamp, "The \"last\" lamp, Caf\xC3\xA9 \xE7\x81\xAF", room);

    world.add(room, "light");
    world.add(room, "transform");
    world.edit<orrery::Light>(room)->lumens = std::numeric_limits<double>::infinity();
    world.edit<orrery::Transform>(room)->position[1] = std::numeric_limits<double>::quiet_NaN();

    world.add(lamp, "camera");
    world.add(lamp, "light");
    world.add(lamp, "mesh");
    world.add(lamp, "transform");
    world.set(lamp, "light", "lumens", orrery::Json(450.5));
    world.set(lamp, "mesh", "model", orrery::Json("a_7f3k2m9q4d1x"));
}

// What hash gave for that world before it was taken from a copy.
constexpr uint64_t awkwardHash = 8772459946022526689u;

TEST_CASE_FIXTURE(Fixture, "a world with awkward values hashes to the number it always has") {
    orrery::World world(schema);
    awkward(world);
    CHECK(orrery::hash(world) == awkwardHash);
    CHECK(orrery::hash(world.copy()) == awkwardHash);
}

TEST_CASE_FIXTURE(Fixture, "a copy keeps what it had while its world changes and goes") {
    std::optional<orrery::World> world(std::in_place, schema);
    awkward(*world);
    auto room = orrery::Id::parse("e_2b8d1x0c9k3m").value();
    auto lamp = orrery::Id::parse("e_7f3k2m9q4d1x").value();
    auto copy = world->copy();

    world->set(lamp, "light", "lumens", orrery::Json(12.0));
    CHECK(orrery::hash(copy) == awkwardHash);

    REQUIRE(world->remove(lamp, "mesh").ok());
    CHECK(orrery::hash(copy) == awkwardHash);

    world->destroy(room);
    CHECK(orrery::hash(copy) == awkwardHash);

    world.reset();
    CHECK(orrery::hash(copy) == awkwardHash);
}

TEST_CASE_FIXTURE(Fixture, "a copied text component holds its text and is destroyed once") {
    schema.add<Note>("note", "", {orrery::field("text", &Note::text)});
    Note::made = Note::gone = 0;
    {
        std::vector<orrery::Copy> copy;
        {
            orrery::World world(schema);
            auto sign = fresh();
            world.create(sign, "Sign");
            world.add(sign, "note");
            copy = world.copy();
        }

        auto moved = std::move(copy);
        REQUIRE(moved.front().components.size() == 1);
        auto note = static_cast<const Note*>(moved.front().components.front().values.get());
        CHECK(note->text == Note{}.text);
    }
    CHECK(Note::made == Note::gone);
}

// Refuses to be copied once it has been copied as often as it's allowed.
struct Brittle {
    static inline int allowed = 0, alive = 0;
    Brittle() { alive++; }
    Brittle(const Brittle&) {
        if (allowed-- == 0) {
            throw std::runtime_error("no more copies");
        }
        alive++;
    }
    Brittle(Brittle&&) noexcept { alive++; }
    Brittle& operator=(Brittle&&) noexcept = default;
    ~Brittle() { alive--; }
};

TEST_CASE_FIXTURE(Fixture, "a copy that fails halfway frees what it had already copied") {
    schema.add<Brittle>("brittle", "", {});
    orrery::World world(schema);
    for (int each = 0; each < 3; each++) {
        auto id = fresh();
        world.create(id, "Glass");
        world.add(id, "brittle");
    }
    const int inWorld = Brittle::alive;

    Brittle::allowed = 2;
    CHECK_THROWS_AS(world.copy(), std::runtime_error);
    CHECK(Brittle::alive == inWorld);
}

TEST_CASE_FIXTURE(Fixture, "a world lists the objects that hold a component, in ID order") {
    orrery::World world(schema);
    CHECK(world.holding<orrery::Light>().empty());

    auto bare = fresh(), lost = fresh(), gone = fresh();
    for (auto id : {bare, lost, gone}) {
        world.create(id, "Thing");
    }
    world.add(lost, "light");
    world.add(gone, "light");

    std::vector<orrery::Id> lamps;
    for (int each = 0; each < 6; each++) {
        auto lamp = fresh();
        world.create(lamp, "Lamp");
        // Objects with other components are stored apart, and they have to come out in one order.
        if (each % 2) {
            world.add(lamp, "transform");
        }
        world.add(lamp, "light");
        lamps.push_back(lamp);
    }
    std::ranges::sort(lamps);

    REQUIRE(world.remove(lost, "light").ok());
    world.destroy(gone);

    CHECK(world.holding<orrery::Light>() == lamps);
}
