// The rules of presence, with the times passed in, so that nothing here waits on a clock.
#include "hub/presence.h"
#include "core/random.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using orrery::Id;
using orrery::Json;
using orrery::Presence;
using orrery::Sighting;

namespace {

Json camera() {
    return orrery::parse(R"({"centre": [1, 2, 3], "distance": 5, "turn": 0, "tilt": 30,
                             "angle": 60})")
        .value();
}

} // namespace

TEST_CASE("a camera not told for three seconds is gone") {
    Presence presence;
    presence.tell("remy", {}, camera(), {}, 0.0);

    CHECK(presence.list(3.0).front().camera == camera());

    const auto later = presence.list(3.1);
    REQUIRE(later.size() == 1);
    CHECK(later.front().camera.isNull());
    CHECK(later.front().age == doctest::Approx(3.1));
}

TEST_CASE("a maker not heard from for thirty seconds is gone") {
    Presence presence;
    presence.say("otis", "moving the lamps", 0.0);

    CHECK(presence.list(30.0).size() == 1);
    CHECK(presence.list(30.1).empty());
}

TEST_CASE("each maker keeps the slot it was met in") {
    Presence presence;
    presence.say("remy", "", 0.0);
    presence.say("otis", "", 0.0);
    presence.say("remy", "", 31.0);

    // Otis has left.
    const auto left = presence.list(31.0);
    REQUIRE(left.size() == 1);
    CHECK(left.front().maker == "remy");
    CHECK(left.front().slot == 0);

    presence.say("otis", "", 32.0);
    CHECK(presence.list(32.0).front().maker == "otis");
    CHECK(presence.list(32.0).front().slot == 1);
}

TEST_CASE("a maker who comes back keeps the slot and nothing they said") {
    Presence presence;
    orrery::Random ids(1);
    const Id scene = Id::make(Id::Kind::scene, ids), object = Id::make(Id::Kind::object, ids);
    presence.say("kit", "", 0.0);
    presence.tell("remy", scene, camera(), {object}, 0.0);
    presence.touched("remy", scene, object, 0.0);
    presence.say("remy", "moving the lamps", 0.0);

    presence.join("remy", 31.0);

    const auto back = presence.list(31.0);
    REQUIRE(back.size() == 1);
    CHECK(back.front().slot == 1);
    CHECK_FALSE(back.front().scene);
    CHECK(back.front().camera.isNull());
    CHECK(back.front().selection.empty());
    CHECK(back.front().trail.empty());
    CHECK(back.front().saying.empty());
}

TEST_CASE("a name is free again once its editor has been gone three seconds") {
    Presence presence;
    CHECK(presence.join("alex", 0.0) == "alex");
    CHECK(presence.join("alex", 1.0) == "alex 2");
    CHECK(presence.join("alex", 2.0) == "alex 3");

    // A camera holds a name as a join does, so only alex 2 and alex 3 have gone quiet.
    presence.tell("alex", {}, camera(), {}, 5.0);
    CHECK(presence.join("alex", 5.5) == "alex 2");

    CHECK(presence.join("alex", 9.0) == "alex");
}

TEST_CASE("an editor that opens under a name just let go keeps only its slot") {
    Presence presence;
    orrery::Random ids(1);
    const Id object = Id::make(Id::Kind::object, ids);
    presence.say("kit", "", 0.0);
    presence.tell("alex", {}, camera(), {object}, 0.0);
    presence.touched("alex", {}, object, 0.0);
    presence.say("alex", "moving the lamps", 0.0);

    // Four seconds on, the first alex is still listed.
    CHECK(presence.join("alex", 4.0) == "alex");

    const auto alex = presence.list(4.0).front();
    CHECK(alex.slot == 1);
    CHECK(alex.selection.empty());
    CHECK(alex.trail.empty());
    CHECK(alex.saying.empty());
    CHECK(alex.age == 0);

    // The name is held again from the join.
    CHECK(presence.join("alex", 6.0) == "alex 2");
}

TEST_CASE("saying or selecting something doesn't hold a name") {
    Presence presence;
    presence.tell("alex", {}, camera(), {}, 0.0);
    presence.tell("alex", {}, {}, {}, 2.0);
    presence.say("alex", "looking round", 2.5);

    // Only the camera held it, and that was four seconds ago.
    CHECK(presence.join("alex", 4.0) == "alex");
}

TEST_CASE("an editor opened under a working agent's name gets the next one") {
    Presence presence;
    presence.say("otis", "moving the lamps", 0.0);

    CHECK(presence.join("otis", 1.0) == "otis 2");
    CHECK(presence.join("otis", 30.0) == "otis 2");
    CHECK(presence.join("otis", 30.1) == "otis");

    // Heard from within three seconds of its last camera, so it was an editor and has closed.
    presence.tell("remy", {}, camera(), {}, 0.0);
    presence.say("remy", "closing", 1.0);
    CHECK(presence.join("remy", 4.5) == "remy");

    // Still heard from long after its camera went, so somebody else is working under it.
    presence.tell("kit", {}, camera(), {}, 0.0);
    presence.say("kit", "still here", 4.0);
    CHECK(presence.join("kit", 5.0) == "kit 2");
}

TEST_CASE("a trail holds eight objects once each, newest first") {
    Presence presence;
    orrery::Random ids(1);
    std::vector<Id> objects;
    for (int each = 0; each < 10; each++) {
        objects.push_back(Id::make(Id::Kind::object, ids));
        presence.touched("otis", {}, objects.back(), 0.0);
    }
    presence.touched("otis", {}, objects[5], 0.0);

    const std::vector<Id> wanted{objects[5], objects[9], objects[8], objects[7], objects[6], objects[4], objects[3], objects[2]};
    CHECK(presence.list(0.0).front().trail == wanted);
}

TEST_CASE("a saying of 120 characters in a three-byte language is let in") {
    std::string saying;
    for (int each = 0; each < 120; each++) {
        saying += "\xE7\x81\xAF";
    }

    CHECK(orrery::readSaying(saying).ok());
    CHECK(orrery::readSaying(saying + "a").error().code == "range");
}

TEST_CASE("a selection over 256 objects, or of something that isn't one, is refused") {
    orrery::Random ids(1);
    Json::List selection(256, Id::make(Id::Kind::object, ids).text());
    CHECK(orrery::readSelection(selection).ok());

    selection.push_back(selection.front());
    CHECK(orrery::readSelection(selection).error().code == "range");

    const Json scene = Id::make(Id::Kind::scene, ids).text();
    CHECK(orrery::readSelection(Json::List{scene}).error().code == "invalid");
    CHECK(orrery::readSelection(Json::List{Json(7)}).error().code == "invalid");
    CHECK(orrery::readSelection(Json("e_ddykaf3a78p6")).error().code == "mismatch");
}
