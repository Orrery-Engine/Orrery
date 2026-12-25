// Meshes on screen: that each is where the world puts it, the way round it says, and that the eye
// knows which object is at each pixel. The camera is at the origin looking down -Z, 60 degrees
// high, unless a test says otherwise.
#include "gpu.h"

#include "render/renderer.h"
#include "world/view.h"

#include <cmath>
#include <set>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::render;


namespace {

// A level with a renderer on it, drawing into one eye.
struct Drawing {
    // Ahead of the renderer, so that it looks after the renderer has closed.
    Quiet quiet;
    Level level;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<Eye> eye;

    // Opens the renderer. Each test puts its objects in the level and then draws.
    void open(int width = 64, int height = 36) {
        auto made = opened(level);
        REQUIRE(made.ok());
        renderer = std::move(made.value());
        eye = renderer->eye(width, height);
        REQUIRE(eye != nullptr);
    }

    // Refreshes from the world, draws one layer and reads it.
    Picture picture(Layer layer = Layer::colour, const View& view = {}) {
        renderer->refresh(level.world);
        REQUIRE(renderer->draw(*eye, view, layer).ok());

        auto read = renderer->read(*eye);
        REQUIRE(read.ok());
        return read.value();
    }

    // The object at each pixel of the last picture.
    std::vector<Id> ids() {
        auto found = renderer->ids(*eye);
        REQUIRE(found.ok());
        return found.value();
    }
};

} // namespace


// A rotation of this many degrees about an axis, as a transform holds it.
static Transform turned(Vec3 position, Vec3 axis, double degrees, Vec3 scale = {1, 1, 1}) {
    Quat turn = about(axis, degrees);
    return {
        {position.x, position.y, position.z},
        {turn.x, turn.y, turn.z, turn.w},
        {scale.x, scale.y, scale.z},
    };
}


// Checks a pixel's colour, allowing each channel 1 either way.
static void checkNear(const Picture& picture, int x, int y, const std::vector<int>& wanted) {
    auto got = colour(picture, x, y);
    CAPTURE(x);
    CAPTURE(y);
    CAPTURE(got[0]);
    CAPTURE(got[1]);
    CAPTURE(got[2]);

    for (int channel = 0; channel < 3; channel++) {
        CHECK(std::abs(got[channel] - wanted[channel]) <= 1);
    }
}


// Whether every pixel is what shows where nothing is drawn.
static bool blank(const Picture& picture) {
    const uint8_t nothing[]{13, 13, 15, 255};
    for (size_t at = 0; at < picture.pixels.size(); at++) {
        if (picture.pixels[at] != nothing[at % 4]) {
            return false;
        }
    }

    return !picture.pixels.empty();
}


TEST_CASE_FIXTURE(Drawing, "a red box in front of the "
                           "camera is red in the middle" *
                               doctest::skip(!gpu())) {
    level.box(level.red(), {{0, 0, -3}});
    open();

    CHECK(colour(picture(), 32, 18) == std::vector<int>{255, 0, 0});
    // There's no light yet.
    CHECK(colour(picture(Layer::lit), 32, 18) == std::vector<int>{255, 0, 0});
    CHECK(colour(picture(Layer::light), 32, 18) == std::vector<int>{255, 0, 0});
}


// 0.5 of linear light is 188 once the sRGB curve is on it.
TEST_CASE_FIXTURE(Drawing, "a colour of a half is "
                           "shown along the sRGB curve" *
                               doctest::skip(!gpu())) {
    std::string text = slurp(repository() / "samples/room/models/box.gltf");
    for (auto at = text.find("0.8"); at != std::string::npos; at = text.find("0.8")) {
        text.replace(at, 3, "0.5");
    }
    level.box(level.model("half.gltf", text), {{0, 0, -3}});
    open();

    CHECK(colour(picture(), 32, 18) == std::vector<int>{188, 188, 188});
}


TEST_CASE_FIXTURE(Drawing, "the face that looks at the "
                           "camera has a normal toward it" *
                               doctest::skip(!gpu())) {
    level.box(level.red(), {{0, 0, -3}});
    open();

    checkNear(picture(Layer::normal), 32, 18, {128, 128, 255});
}


// The parent halves depth and the child is turned 45 degrees inside it, which skews the box into a
// diamond seen from above. The face that was toward +Z looks along (0.707, 0, 0.707) after the
// turn. A normal goes through the inverse of the parent's scale, so it's (0.707, 0, 1.414) and then
// (0.447, 0, 0.894) at length 1, which shows as 185, 128, 242. The face that was toward -X is its
// mirror image, at 70. The object's own matrix would give 241 and 14.
TEST_CASE_FIXTURE(Drawing, "a turned box unevenly scaled has "
                           "the normals worked out by hand" *
                               doctest::skip(!gpu())) {
    Id red = level.red();
    Id parent = level.box(Id{}, {{0, 0, -4}, {0, 0, 0, 1}, {1, 1, 0.5}});
    level.box(red, turned({0, 0, 0}, {0, 1, 0}, 45), parent);
    open(640, 360);

    Picture seen = picture(Layer::normal);

    checkNear(seen, 349, 180, {185, 128, 242});
    checkNear(seen, 291, 180, {70, 128, 242});
}


// With one side mirrored every triangle winds the other way. Culling would show the far face, and
// cofactors with their sign left alone would turn the normal round.
TEST_CASE_FIXTURE(Drawing, "a mirrored box shows its near face, "
                           "with a normal toward the camera" *
                               doctest::skip(!gpu())) {
    Id red = level.red();
    level.box(red, {{-1, 0, -4}, {0, 0, 0, 1}, {-1, 1, 1}});
    level.box(red, {{1, 0, -4}, {0, 0, 0, 1}, {1, 1, -1}});
    open();

    Picture seen = picture(Layer::normal);

    checkNear(seen, 24, 18, {128, 128, 255});
    checkNear(seen, 40, 18, {128, 128, 255});
}


// A bar turned upright and moved to the right, so that rows swapped for columns would lay it flat
// or put it somewhere else.
TEST_CASE_FIXTURE(Drawing, "a bar turned and moved "
                           "covers the pixels it should" *
                               doctest::skip(!gpu())) {
    Id bar = level.box(level.red(), turned({1, 0, -4}, {0, 0, 1}, 90, {2, 0.2, 0.2}));
    open();
    picture();

    auto seen = ids();

    CHECK(seen[12 * 64 + 40] == bar);
    CHECK(seen[24 * 64 + 40] == bar);
    CHECK(seen[18 * 64 + 46] == Id{});
    CHECK(seen[18 * 64 + 32] == Id{});
}


TEST_CASE_FIXTURE(Drawing, "a camera turned and moved "
                           "sees what it's turned to" *
                               doctest::skip(!gpu())) {
    Id box = level.box(level.red(), {{2, 1, 0}});
    open();
    View view{{5, 1, 0}, about({0, 1, 0}, 90)};

    Picture seen = picture(Layer::normal, view);

    CHECK(ids()[18 * 64 + 32] == box);
    // The face toward the camera looks along +X, in the world and not as the camera has it.
    checkNear(seen, 32, 18, {255, 128, 128});
}


// Positions are taken from the camera's in doubles. A float 100 km out steps by 8 mm, which here is
// more than a pixel.
TEST_CASE_FIXTURE(Drawing, "a box 100 km out looks "
                           "as it does at the origin" *
                               doctest::skip(!gpu())) {
    Id box = level.box(level.red(), {});
    open(640, 360);
    auto from = [&](double out) {
        Vec3 spot{out + 0.0035, 0.0035, -1.4};
        *level.world.edit<Transform>(box) = turned(spot, {0, 1, 0}, 30, {0.5, 0.5, 0.5});
        return picture(Layer::normal, View{{out, 0, 0}});
    };

    Picture here = from(0);
    Picture there = from(100000);

    CHECK_FALSE(blank(here));
    CHECK(differ(here, there).value().worst == 0);
}


TEST_CASE_FIXTURE(Drawing, "the object at the middle pixel is "
                           "the box, and at a corner there's none" *
                               doctest::skip(!gpu())) {
    Id box = level.box(level.red(), {{0, 0, -3}});
    open(50, 20);
    picture();

    auto seen = ids();

    REQUIRE(seen.size() == 50 * 20);
    CHECK(seen[10 * 50 + 25] == box);
    CHECK(seen[0] == Id{});
    CHECK(seen.back() == Id{});
}


// Objects are drawn in the order of their IDs, so each way round is tried, and neither can pass on
// which was drawn last.
TEST_CASE_FIXTURE(Drawing, "the nearer of two "
                           "boxes is the one drawn" *
                               doctest::skip(!gpu())) {
    Id red = level.red();
    open();

    for (bool nearFirst : {true, false}) {
        CAPTURE(nearFirst);
        Id front{uint64_t(nearFirst ? 1 : 2)};
        Id behind{uint64_t(nearFirst ? 2 : 1)};
        level.box(red, {{0, 0, -3}}, {}, front);
        level.box(red, {{0, 0, -5}, {0, 0, 0, 1}, {3, 3, 1}}, {}, behind);
        picture();

        auto seen = ids();

        CHECK(seen[18 * 64 + 32] == front);
        // Past the near box's edge the far one shows.
        CHECK(seen[18 * 64 + 40] == behind);
        level.world.destroy(front);
        level.world.destroy(behind);
    }
}


// Two models make two draws, and the second has to find its own objects.
TEST_CASE_FIXTURE(Drawing, "boxes of two models each draw "
                           "in their own place and colour" *
                               doctest::skip(!gpu())) {
    Id red = level.red();
    Id grey = level.grey();
    Id left = level.box(red, {{-1.5, 0, -4}});
    Id middle = level.box(grey, {{0, 0, -4}});
    Id right = level.box(red, {{1.5, 0, -4}});
    open();

    Picture seen = picture();
    auto at = ids();

    CHECK(colour(seen, 20, 18) == std::vector<int>{255, 0, 0});
    CHECK(colour(seen, 32, 18) == std::vector<int>{231, 231, 231});
    CHECK(colour(seen, 44, 18) == std::vector<int>{255, 0, 0});
    CHECK(at[18 * 64 + 20] == left);
    CHECK(at[18 * 64 + 32] == middle);
    CHECK(at[18 * 64 + 44] == right);
}


TEST_CASE_FIXTURE(Drawing, "a scene with nothing "
                           "in it is blank" *
                               doctest::skip(!gpu())) {
    open(50, 20);

    for (Layer layer : {Layer::colour, Layer::normal}) {
        CHECK(blank(picture(layer)));
    }

    CHECK(ids() == std::vector<Id>(50 * 20));
}


TEST_CASE_FIXTURE(Drawing, "an eye nobody has drawn is "
                           "blank, with no object anywhere" *
                               doctest::skip(!gpu())) {
    open(50, 20);

    auto read = renderer->read(*eye);

    REQUIRE(read.ok());
    CHECK(blank(read.value()));
    CHECK(ids() == std::vector<Id>(50 * 20));
}


TEST_CASE_FIXTURE(Drawing, "a mesh with no model draws "
                           "nothing and is no fault" *
                               doctest::skip(!gpu())) {
    level.box(Id{}, {{0, 0, -3}});
    open();

    CHECK(blank(picture()));
    CHECK(level.models.faults().empty());
}


// The buffer that says where each object is has to grow with them.
TEST_CASE_FIXTURE(Drawing, "objects added after a frame "
                           "are all drawn in the next" *
                               doctest::skip(!gpu())) {
    Id red = level.red();
    Id first = level.box(red, {{-1.5, 0, -4}});
    open();
    picture();

    Id second = level.box(red, {{0, 0, -4}});
    Id third = level.box(red, {{1.5, 0, -4}});
    picture();
    auto seen = ids();

    CHECK(seen[18 * 64 + 20] == first);
    CHECK(seen[18 * 64 + 32] == second);
    CHECK(seen[18 * 64 + 44] == third);
}


TEST_CASE_FIXTURE(Drawing, "two eyes of different "
                           "sizes draw one scene" *
                               doctest::skip(!gpu())) {
    level.box(level.red(), {{0, 0, -3}});
    open();
    auto other = renderer->eye(50, 20);
    REQUIRE(other != nullptr);
    picture();

    REQUIRE(renderer->draw(*other, {}, Layer::colour).ok());
    auto second = renderer->read(*other);
    auto first = renderer->read(*eye);

    CHECK(colour(second.value(), 25, 10) == std::vector<int>{255, 0, 0});
    CHECK(colour(first.value(), 32, 18) == std::vector<int>{255, 0, 0});
}


TEST_CASE_FIXTURE(Drawing, "a model exported again is drawn "
                           "as it is now at the next refresh" *
                               doctest::skip(!gpu())) {
    Id model = level.red();
    level.box(model, {{0, 0, -3}});
    open();
    picture();

    std::string grey = slurp(repository() / "samples/room/models/box.gltf");
    std::ofstream(level.folder.path / "models/red.gltf", std::ios::binary) << grey;
    level.models.changed(model);
    REQUIRE(level.models.wait(model).ok());

    CHECK(colour(picture(), 32, 18) == std::vector<int>{231, 231, 231});
}


// The room's camera is at (0, 1.6, 2.3) and isn't turned. The walls, floor and ceiling run past its
// view and the table is in the middle of it. The crate is low and close, and only the far part of
// its top is over the bottom edge. So all seven meshes show.
TEST_CASE("every mesh in "
          "the room draws" *
          doctest::skip(!gpu())) {
    Quiet quiet;
    Level level(repository() / "samples/room");
    auto scenes = level.project.scenes(level.migrations);
    REQUIRE(scenes.size() == 1);
    auto records = level.project.read(scenes[0].id, level.schema, level.migrations);
    REQUIRE(records.ok());

    Id camera;
    for (const auto& record : records.value()) {
        REQUIRE(put(level.world, record, {}).ok());
        Id object = record.id;
        if (const Mesh* mesh = level.world.read<Mesh>(object)) {
            REQUIRE(level.models.wait(mesh->model).ok());
        }
        if (level.world.read<Camera>(object)) {
            camera = object;
        }
    }

    auto renderer = opened(level);
    REQUIRE(renderer.ok());
    renderer.value()->refresh(level.world);
    auto eye = renderer.value()->eye(320, 180);
    auto looking = view(level.world, camera);
    REQUIRE(looking.ok());
    REQUIRE(renderer.value()->draw(*eye, looking.value()).ok());

    std::set<std::string> seen;
    auto found = renderer.value()->ids(*eye);
    REQUIRE(found.ok());
    for (Id object : found.value()) {
        if (object) {
            seen.insert(level.world.name(object));
        }
    }

    std::set<std::string> meshes{
        "Back wall", "Ceiling", "Crate", "Floor", "Left wall", "Right wall", "Table",
    };
    CHECK(seen == meshes);
}
