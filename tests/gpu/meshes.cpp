// Meshes on screen: that each is where the world puts it, the way round it says, and that the eye
// knows which object is at each pixel. The camera is at the origin looking down -Z, 60 degrees
// high, unless a test says otherwise.
#include "gpu.h"

#include "command/command.h"
#include "render/renderer.h"
#include "render/scene.h"
#include "world/view.h"

#include <cmath>
#include <random>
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
        return drawn(layer, view);
    }

    // Draws what the renderer holds as it is, with nothing read from the world first.
    Picture drawn(Layer layer = Layer::colour, const View& view = {}) {
        REQUIRE(renderer->draw(*eye, view, {}, layer).ok());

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

    // Does a command to the world, and gives back the objects it says were touched.
    std::vector<Id> apply(const std::string& method, Json params) {
        Commands commands(level.schema, level.migrations);
        Command command{method, std::move(params), "remy"};
        auto outcome = commands.apply(level.world, command, level.random);
        REQUIRE(outcome.ok());

        std::vector<Id> touched;
        for (const auto& touch : outcome.value().touched) {
            touched.push_back(touch.object);
        }

        return touched;
    }

    // Sets one value of an object by command, and tells the renderer what was touched.
    void set(Id object, const char* path, Json value) {
        Json::Map params{{"id", object.text()}, {"path", path}, {"value", std::move(value)}};
        renderer->changed(level.world, apply("object.set", std::move(params)));
    }

    // Deletes an object by command, and tells the renderer what was touched.
    void remove(Id object) {
        Json::Map params{{"id", object.text()}};
        renderer->changed(level.world, apply("object.delete", std::move(params)));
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
    // There's no light in the level. Its light alone is black, and lit keeps the flat colour.
    CHECK(colour(picture(Layer::lit), 32, 18) == std::vector<int>{255, 0, 0});
    CHECK(colour(picture(Layer::light), 32, 18) == std::vector<int>{0, 0, 0});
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

    REQUIRE(renderer->draw(*other, {}, {}, Layer::colour).ok());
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


// A position or a scale as a command takes it.
static Json three(double x, double y, double z) { return Json::List{x, y, z}; }


// With the camera as it is, a box 4 m ahead at -1.5 across is over pixel 20 and one at 1.5 is over
// pixel 44, both at row 18.
TEST_CASE_FIXTURE(Drawing, "a box moved by a command "
                           "is drawn where it went" *
                               doctest::skip(!gpu())) {
    Id box = level.box(level.red(), {{-1.5, 0, -4}});
    open();
    picture();

    set(box, "transform.position", three(1.5, 0, -4));
    Picture seen = drawn();

    CHECK(colour(seen, 44, 18) == std::vector<int>{255, 0, 0});
    CHECK(colour(seen, 20, 18) == std::vector<int>{13, 13, 15});
}


TEST_CASE_FIXTURE(Drawing, "a box under a moved "
                           "parent goes with it" *
                               doctest::skip(!gpu())) {
    Id parent = level.box(Id{}, {{0, 0, -4}});
    level.box(level.red(), {{-1.5, 0, 0}}, parent);
    open();
    picture();

    set(parent, "transform.position", three(3, 0, -4));
    Picture seen = drawn();

    CHECK(colour(seen, 44, 18) == std::vector<int>{255, 0, 0});
    CHECK(colour(seen, 20, 18) == std::vector<int>{13, 13, 15});
}


TEST_CASE_FIXTURE(Drawing, "an object put under another "
                           "parent is drawn at its new place" *
                               doctest::skip(!gpu())) {
    Id left = level.box(Id{}, {{-1.5, 0, -4}});
    Id right = level.box(Id{}, {{1.5, 0, -4}});
    Id box = level.box(level.red(), {}, left);
    open();
    picture();

    set(box, "parent", right.text());
    Picture seen = drawn();

    CHECK(colour(seen, 44, 18) == std::vector<int>{255, 0, 0});
    CHECK(colour(seen, 20, 18) == std::vector<int>{13, 13, 15});
}


TEST_CASE_FIXTURE(Drawing, "an object given another model "
                           "stops drawing the old one" *
                               doctest::skip(!gpu())) {
    Id box = level.box(level.red(), {{0, 0, -3}});
    Id grey = level.grey();
    open();
    picture();

    set(box, "mesh.model", grey.text());

    CHECK(colour(drawn(), 32, 18) == std::vector<int>{231, 231, 231});
    CHECK(ids()[18 * 64 + 32] == box);
}


TEST_CASE_FIXTURE(Drawing, "a deleted object is "
                           "gone from the next picture" *
                               doctest::skip(!gpu())) {
    Id box = level.box(level.red(), {{0, 0, -3}});
    open();
    picture();

    remove(box);

    CHECK(blank(drawn()));
    CHECK(ids() == std::vector<Id>(64 * 36));
}


TEST_CASE_FIXTURE(Drawing, "a deleted parent takes "
                           "its children's boxes with it" *
                               doctest::skip(!gpu())) {
    Id red = level.red();
    Id parent = level.box(Id{}, {{0, 0, -4}});
    Id child = level.box(red, {{-1.5, 0, 0}}, parent);
    level.box(red, {{3, 0, 0}}, child);
    open();
    picture();

    remove(parent);

    CHECK(blank(drawn()));
}


// The first time a model is asked for there's nothing to give, whatever the importer's thread does
// next. So the model is one nobody has asked for.
TEST_CASE_FIXTURE(Drawing, "an object whose model is still "
                           "importing draws nothing and then draws" *
                               doctest::skip(!gpu())) {
    std::string text = slurp(repository() / "tests/gpu/models/red.gltf");
    Id model = level.added("late.gltf", text);
    level.box(model, {{0, 0, -3}});
    open();

    CHECK(blank(picture()));

    REQUIRE(level.models.wait(model).ok());
    renderer->changed(level.world, {});

    CHECK(colour(drawn(), 32, 18) == std::vector<int>{255, 0, 0});
}


TEST_CASE_FIXTURE(Drawing, "a model that won't import "
                           "draws a stand-in and is listed" *
                               doctest::skip(!gpu())) {
    Id model = level.added("broken.gltf", "not a model");
    level.box(model, {{0, 0, -3}});
    open();
    picture();
    REQUIRE_FALSE(level.models.wait(model).ok());

    auto faults = renderer->faults();

    REQUIRE(faults.size() == 1);
    CHECK(faults[0].path == "models/broken.gltf");
    CHECK(colour(picture(), 32, 18) == std::vector<int>{255, 0, 255});
    checkNear(picture(Layer::normal), 32, 18, {128, 128, 255});
}


// The near face is 3.5 m ahead. A metre box there is 9 pixels wide, and three times as wide it
// runs from pixel 19 to 45.
TEST_CASE_FIXTURE(Drawing, "a stand-in is a metre box "
                           "with the object's scale on it" *
                               doctest::skip(!gpu())) {
    Id model = level.added("broken.gltf", "not a model");
    level.box(model, {{0, 0, -4}, {0, 0, 0, 1}, {3, 1, 1}});
    REQUIRE_FALSE(level.models.wait(model).ok());
    open();

    Picture seen = picture();

    CHECK(colour(seen, 21, 18) == std::vector<int>{255, 0, 255});
    CHECK(colour(seen, 43, 18) == std::vector<int>{255, 0, 255});
    CHECK(colour(seen, 16, 18) == std::vector<int>{13, 13, 15});
    CHECK(colour(seen, 48, 18) == std::vector<int>{13, 13, 15});
    CHECK(colour(seen, 32, 11) == std::vector<int>{13, 13, 15});
    CHECK(colour(seen, 32, 25) == std::vector<int>{13, 13, 15});
}


TEST_CASE_FIXTURE(Drawing, "a mended model takes "
                           "its stand-in's place" *
                               doctest::skip(!gpu())) {
    Id model = level.added("mended.gltf", "not a model");
    level.box(model, {{0, 0, -3}});
    REQUIRE_FALSE(level.models.wait(model).ok());
    open();
    picture();

    std::string text = slurp(repository() / "tests/gpu/models/red.gltf");
    std::ofstream(level.folder.path / "models/mended.gltf", std::ios::binary) << text;
    level.models.changed(model);
    REQUIRE(level.models.wait(model).ok());
    renderer->changed(level.world, {});

    CHECK(colour(drawn(), 32, 18) == std::vector<int>{255, 0, 0});
}


TEST_CASE_FIXTURE(Drawing, "a model whose new export "
                           "is broken draws as it was" *
                               doctest::skip(!gpu())) {
    Id model = level.red();
    level.box(model, {{0, 0, -3}});
    open();
    picture();

    std::ofstream(level.folder.path / "models/red.gltf", std::ios::binary) << "not a model";
    level.models.changed(model);
    REQUIRE_FALSE(level.models.wait(model).ok());

    CHECK(colour(picture(), 32, 18) == std::vector<int>{255, 0, 0});
    CHECK(renderer->faults().size() == 1);
}


// Seen from inside the renderer, as a shape that's kept shows in no picture.
TEST_CASE("a shape no object uses is let go" * doctest::skip(!gpu())) {
    Quiet quiet;
    Level level;
    Id red = level.red();
    Id grey = level.grey();
    Id one = level.box(red, {});
    Id other = level.box(red, {});

    auto device = direct3d::open(false);
    REQUIRE(device.ok());
    nvrhi::IDevice& card = *device.value().nvrhi;
    auto commands = card.createCommandList();
    render::Scene scene{level.models};
    commands->open();
    scene.refresh(card, *commands, level.world);

    level.world.destroy(one);
    scene.changed(card, *commands, level.world, std::vector<Id>{one});
    CHECK(scene.shapes.count(red) == 1);

    level.world.edit<Mesh>(other)->model = grey;
    scene.changed(card, *commands, level.world, std::vector<Id>{other});
    CHECK(scene.shapes.count(red) == 0);
    CHECK(scene.shapes.count(grey) == 1);

    level.world.destroy(other);
    scene.refresh(card, *commands, level.world);
    CHECK(scene.shapes.empty());

    commands->close();
    card.executeCommandList(commands);
    card.waitForIdle();
}


// Three hundred commands of every kind that changes what's drawn, in an order fixed by the seed,
// each passed to changed. A second renderer then reads the same world whole.
TEST_CASE_FIXTURE(Drawing, "after many changes in a mixed order "
                           "the picture is what a refresh gives" *
                               doctest::skip(!gpu())) {
    const Id models[]{level.red(), level.grey()};
    std::vector<Id> objects;
    open(320, 180);
    picture();

    std::mt19937 dice(21);
    auto roll = [&](int sides) { return int(dice() % sides); };
    auto spot = [&] { return three(roll(9) - 4, roll(5) - 2, -8 - roll(3)); };

    for (int step = 0; step < 300; step++) {
        int action = objects.empty() ? 0 : roll(6);

        if (action == 0) {
            Id parent = objects.empty() || roll(2) ? Id{} : objects[roll(int(objects.size()))];
            Id object = level.box(models[roll(2)], {{double(roll(5) - 2), 0, -8}}, parent);
            objects.push_back(object);
            renderer->changed(level.world, std::vector<Id>{object});
            continue;
        }

        Id object = objects[roll(int(objects.size()))];
        if (action == 1) {
            remove(object);
            std::erase_if(objects, [&](Id each) { return !level.world.has(each); });
        } else if (action == 2) {
            set(object, "transform.position", spot());
        } else if (action == 3) {
            set(object, "mesh.model", models[roll(2)].text());
        } else if (action == 4) {
            // To the top, as a parent picked at random could be under the object.
            set(object, "parent", nullptr);
        } else {
            Id parent = objects[roll(int(objects.size()))];
            if (parent != object && !level.world.parent(parent)) {
                set(object, "parent", nullptr);
                if (level.world.children(object).empty()) {
                    set(object, "parent", parent.text());
                }
            }
        }
    }

    Picture kept = drawn();
    std::vector<Id> keptIds = ids();

    auto fresh = opened(level);
    REQUIRE(fresh.ok());
    // An eye has to go before the renderer that made it.
    eye.reset();
    renderer = std::move(fresh.value());
    eye = renderer->eye(320, 180);
    Picture whole = picture();

    CHECK_FALSE(blank(whole));
    CHECK(keptIds == ids());
    CHECK(differ(kept, whole).value().worst == 0);
}


// Whether every pixel of a picture from this row down has an object.
static bool covered(const std::vector<Id>& seen, int width, int row) {
    for (size_t pixel = size_t(row) * width; pixel < seen.size(); pixel++) {
        if (!seen[pixel]) {
            return false;
        }
    }

    return true;
}


// Four of the 10 m boxes meet at the origin, with their tops at height 0, and the floor runs 30 m
// each way. A level camera 1.6 m up has its horizon at row 90 of 180, and from row 106 down it
// sees nothing but floor within 16 m.
TEST_CASE_FIXTURE(Drawing, "the floor is drawn under a camera "
                           "that stands exactly over a box's edge" *
                               doctest::skip(!gpu())) {
    Id grey = level.grey();
    for (double x = -25; x <= 25; x += 10) {
        for (double z = -25; z <= 25; z += 10) {
            level.box(grey, {{x, -0.1, z}, {0, 0, 0, 1}, {10, 0.2, 10}});
        }
    }
    open(330, 180);
    renderer->refresh(level.world);

    // The corner, an edge running each way, and a millimetre to either side of them.
    const std::pair<double, double> spots[]{
        {0, 0},           {3, 0},      {0, 3},      // on them
        {0.001, 0.001},   {3, 0.001},  {0.001, 3},  // past them
        {-0.001, -0.001}, {3, -0.001}, {-0.001, 3}, // short of them
    };

    for (double turn : {0.0, 45.0, 90.0, 180.0, -90.0}) {
        for (auto [x, z] : spots) {
            CAPTURE(turn);
            CAPTURE(x);
            CAPTURE(z);
            drawn(Layer::colour, View{{x, 1.6, z}, about({0, 1, 0}, turn)});

            CHECK(covered(ids(), 330, 106));
        }
    }
}


// The box reaches from 4 cm to 6 cm ahead.
TEST_CASE_FIXTURE(Drawing, "something nearer than the camera's "
                           "nearest is not drawn" *
                               doctest::skip(!gpu())) {
    Id box = level.box(level.red(), {{0, 0, -0.05}, {0, 0, 0, 1}, {0.02, 0.02, 0.02}});
    open();

    picture();
    CHECK(ids()[18 * 64 + 32] == Id{});

    View closer;
    closer.nearest = 0.01;
    drawn(Layer::colour, closer);
    CHECK(ids()[18 * 64 + 32] == box);
}


// The room's camera is at (0, 1.6, 2.3) and isn't turned. The walls, floor and ceiling run past its
// view and the table is in the middle of it. The crate is low and close, and only the far part of
// its top is over the bottom edge. So all seven meshes show.
TEST_CASE("every mesh in "
          "the room draws" *
          doctest::skip(!gpu())) {
    Quiet quiet;
    Level level(repository() / "samples/room");
    Id camera = level.load();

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
