#include "core/id.h"

#include <doctest/doctest.h>

#include <string>
#include <unordered_set>

TEST_CASE("an object ID reads as e, an underscore and twelve characters") {
    orrery::Random random(1);
    auto text = orrery::Id::make(orrery::Id::Kind::object, random).text();
    CHECK(text.size() == 14);
    CHECK(text.substr(0, 2) == "e_");
    CHECK(text.find_first_not_of("0123456789abcdefghjkmnpqrstvwxyz", 2) == std::string::npos);
}

TEST_CASE("an asset ID reads as a, an underscore and twelve characters") {
    orrery::Random random(3);
    auto id = orrery::Id::make(orrery::Id::Kind::asset, random);
    CHECK(id.text().size() == 14);
    CHECK(id.text().substr(0, 2) == "a_");
    CHECK(orrery::Id::parse(id.text()).value() == id);
    CHECK(id.kind() == orrery::Id::Kind::asset);
}

TEST_CASE("an ID survives being written and read back") {
    orrery::Random random(2);
    auto id = orrery::Id::make(orrery::Id::Kind::scene, random);
    CHECK(orrery::Id::parse(id.text()).value() == id);
    CHECK(id.kind() == orrery::Id::Kind::scene);
}

TEST_CASE("a malformed ID is refused as invalid") {
    // The last one is well formed but spells the empty ID, which no file may name.
    for (auto text : {"", "e_", "e_7f3k2m9q", "x_7f3k2m9q4d1x", "e_7f3k2m9q4d1i", "e-7f3k2m9q4d1x", "e_000000000000"})
        CHECK(orrery::Id::parse(text).error().code == "invalid");
}

TEST_CASE("a scene, prefab or asset ID of twelve zeros is a real ID") {
    for (auto text : {"s_000000000000", "p_000000000000", "a_000000000000"}) {
        auto id = orrery::Id::parse(text).value();
        CHECK(static_cast<bool>(id));
        CHECK(id.text() == text);
    }
    CHECK_FALSE(static_cast<bool>(orrery::Id{}));
}

TEST_CASE("a million fresh IDs are all different") {
    auto random = orrery::Random::fresh();
    std::unordered_set<uint64_t> seen;
    for (int each = 0; each < 1000000; each++) seen.insert(orrery::Id::make(orrery::Id::Kind::object, random).bits);
    CHECK(seen.size() == 1000000);
}

TEST_CASE("the same seed gives the same numbers") {
    orrery::Random first(42), second(42), other(43);
    CHECK(first.next() == second.next());
    CHECK(first.state() == second.state());
    CHECK(first.next() != other.next());
}

TEST_CASE("seed 42 gives the numbers PCG's published demo prints") {
    // From pcg32-demo, which seeds with 42 on stream 54. A saved replay breaks if these ever change.
    orrery::Random random(42);
    for (uint32_t published : {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu})
        CHECK(random.next() == published);
}

TEST_CASE("a unit number is one draw scaled to below 1") {
    orrery::Random random(42), same(42);
    for (int each = 0; each < 1000; each++) {
        double unit = random.unit();
        CHECK(unit >= 0);
        CHECK(unit < 1);
        CHECK(unit == same.next() / 4294967296.0);
    }
}
