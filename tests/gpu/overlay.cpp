// What is drawn over a picture: where each line falls, how wide it is, and what hides it. A pixel
// is worked out here with none of the renderer's own code.
#include "gpu.h"

#include "render/renderer.h"
#include "world/view.h"

#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace orrery;
using namespace orrery::render;


namespace {

// Pixels in most pictures. Neither is a multiple of 64, so that the card pads its rows, and both
// are odd, so that a pixel sits exactly in the middle.
constexpr int width = 101;
constexpr int height = 71;
constexpr int middle = width / 2;
constexpr int centre = height / 2;

constexpr Colour red{1, 0, 0};
constexpr Colour green{0, 1, 0};

const std::vector<int> pureRed{255, 0, 0};
const std::vector<int> pureGreen{0, 255, 0};
const std::vector<int> blank{13, 13, 15};


// A camera at the origin looking down -Z, 90 degrees high, so that a metre at a metre's distance
// is half the picture's height.
View ahead() {
    View view;
    view.angle = 90;
    return view;
}


// A camera this high, looking down this many degrees.
View standing(double up, double down, double turn = 0) {
    Quat look = about({0, 1, 0}, turn) * about({1, 0, 0}, -down);
    return {{0, up, 0}, look};
}


// A level with a renderer on it, drawing flat colours into one eye.
struct Marked {
    // Ahead of the renderer, so that it looks after the renderer has closed.
    Quiet quiet;
    Level level;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<Eye> eye;

    void open(int across = width, int down = height) {
        auto made = opened(level);
        REQUIRE(made.ok());
        renderer = std::move(made.value());
        eye = renderer->eye(across, down);
        REQUIRE(eye != nullptr);
    }

    // Refreshes from the world, draws with these strokes on top and reads it.
    Picture picture(const View& view, std::vector<Overlay::Stroke> strokes = {}, // drawn over it
                    Layer layer = Layer::colour) {
        renderer->refresh(level.world);
        REQUIRE(renderer->draw(*eye, view, {std::move(strokes)}, layer).ok());

        auto read = renderer->read(*eye);
        REQUIRE(read.ok());
        return read.value();
    }

    std::vector<Id> ids() {
        auto found = renderer->ids(*eye);
        REQUIRE(found.ok());
        return found.value();
    }

    // A grey box of this size about this point.
    Id block(Vec3 at, Vec3 size, Quat turn = {}) {
        Transform placed{{at.x, at.y, at.z},
                         {turn.x, turn.y, turn.z, turn.w}, // and then how big
                         {size.x, size.y, size.z}};
        return level.box(grey, placed);
    }

    Id grey = level.grey();
};


// The same strokes, shown where something is in front of them or not.
std::vector<Overlay::Stroke> seeThrough(std::vector<Overlay::Stroke> strokes, bool through) {
    for (auto& stroke : strokes) {
        stroke.through = through;
    }

    return strokes;
}


// Lines that lie on a floor at height 0, running away from the camera and across it.
std::vector<Overlay::Stroke> gridLines(double wide) {
    std::vector<Overlay::Stroke> lines;
    for (double x : {-7.0, -2.0, -0.3, 0.0, 1.0, 4.5}) {
        lines.push_back({{x, 0, 3}, {x, 0, -90}, red, wide});
    }
    for (double z : {-0.7, -2.0, -5.0, -13.0, -40.0, -85.0}) {
        lines.push_back({{-60, 0, z}, {60, 0, z}, red, wide});
    }

    return lines;
}

} // namespace


TEST_CASE_FIXTURE(Marked, "a stroke three pixels wide "
                          "covers three pixels" *
                              doctest::skip(!gpu())) {
    open();

    Picture across = picture(ahead(), {{{-2, 0, -5}, {2, 0, -5}, red, 3}});
    Picture down = picture(ahead(), {{{0, -2, -5}, {0, 2, -5}, red, 3}});

    for (int off : {-1, 0, 1}) {
        CHECK(colour(across, middle, centre + off) == pureRed);
        CHECK(colour(down, middle + off, centre) == pureRed);
    }
    for (int off : {-2, 2}) {
        CHECK(colour(across, middle, centre + off) == blank);
        CHECK(colour(down, middle + off, centre) == blank);
    }
}


TEST_CASE_FIXTURE(Marked, "a later stroke goes over an earlier one" * doctest::skip(!gpu())) {
    open();

    std::vector<Overlay::Stroke> crossed{
        {{-2, 0, -5}, {2, 0, -5}, red, 3},
        {{0, -2, -5}, {0, 2, -5}, green, 3},
    };
    Picture seen = picture(ahead(), crossed);

    CHECK(colour(seen, middle, centre) == pureGreen);
}


// The wall's front is 4 m off and the line 6 m.
TEST_CASE_FIXTURE(Marked, "a stroke behind a wall shows faintly when "
                          "drawn through and not at all otherwise" *
                              doctest::skip(!gpu())) {
    block({0, 0, -4.5}, {2, 2, 1});
    open();
    std::vector<Overlay::Stroke> line{{{-0.5, 0, -6}, {0.5, 0, -6}, red, 3}};

    auto wall = colour(picture(ahead()), middle, centre);
    Picture hidden = picture(ahead(), seeThrough(line, false));
    Picture through = picture(ahead(), line);

    CHECK(colour(hidden, middle, centre) == wall);
    // The picture's own alpha stays whole, though the line's share of the pixel is a third.
    CHECK(through.pixels[size_t(centre * width + middle) * 4 + 3] == 255);
    auto seen = colour(through, middle, centre);
    CHECK(std::abs(seen[0] - (wall[0] * 2 + 255) / 3) <= 1);
    CHECK(std::abs(seen[1] - wall[1] * 2 / 3) <= 1);
    CHECK(std::abs(seen[2] - wall[2] * 2 / 3) <= 1);
}


// Every pixel of flat colour is either the box's one colour or blank, so anything drawn over shows.
TEST_CASE_FIXTURE(Marked, "an empty overlay changes no pixel" * doctest::skip(!gpu())) {
    block({0, -1, -4}, {2, 1, 1});
    open();

    // After a frame with a line, so that nothing of it is left over.
    picture(ahead(), {{{-2, 0, -5}, {2, 0, -5}, red, 3}});
    Picture empty = picture(ahead());

    auto seen = ids();
    auto box = colour(empty, middle, centre + 10);
    REQUIRE(seen[size_t((centre + 10) * width + middle)]);

    int wrong = 0;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            wrong += colour(empty, x, y) != (seen[size_t(y * width + x)] ? box : blank);
        }
    }
    CHECK(wrong == 0);
}


// A line that's hidden anywhere shows differently drawn through, so the two are the same only when
// the whole of every line is seen. Very low is where the floor's depth changes fastest.
TEST_CASE_FIXTURE(Marked, "a line lying on a floor is whole, near and "
                          "far, from high up and from very low" *
                              doctest::skip(!gpu())) {
    block({0, -0.1, -90}, {140, 0.2, 200});
    open(501, 361);

    const std::pair<const char*, View> views[]{
        {"high up", standing(9, 40)},
        {"at eye height", standing(1.6, 8)},
        {"turned", standing(1.6, 20, 33)},
        {"very low", standing(0.05, 0)},
        {"very low and turned", standing(0.02, 0.5, -51)},
    };

    for (const auto& [from, view] : views) {
        for (double wide : {1.0, 1.5, 3.0, 8.0}) {
            CAPTURE(from);
            CAPTURE(wide);
            Picture bare = picture(view);
            Picture whole = picture(view, gridLines(wide));
            Picture tested = picture(view, seeThrough(gridLines(wide), false));

            CHECK(differ(bare, whole).value().worst > 100);
            CHECK(differ(whole, tested).value().worst == 0);
        }
    }
}


// The wall faces the camera, then stands at a slant to it, with the line behind its face.
TEST_CASE_FIXTURE(Marked, "a line a centimetre behind a wall is hidden" * doctest::skip(!gpu())) {
    Id wall = block({}, {1, 1, 1});
    open(1001, 721);

    for (double far : {2.0, 5.0, 20.0}) {
        for (double turn : {0.0, 45.0, -70.0}) {
            CAPTURE(far);
            CAPTURE(turn);

            Quat turned = about({0, 1, 0}, turn);
            Vec3 along = rotate(turned, {1, 0, 0});
            Vec3 out = rotate(turned, {0, 0, 1});
            Vec3 face{0, 0, -far};
            Vec3 middleOfWall = face - out * 0.5;
            *level.world.edit<Transform>(wall) = {
                {middleOfWall.x, middleOfWall.y, middleOfWall.z},
                {turned.x, turned.y, turned.z, turned.w},
                {far, far, 1},
            };

            auto line = [&](double off) {
                Vec3 at = face + out * off;
                Vec3 reach = along * (far / 4);
                Vec3 rise{0, far / 4, 0};
                return std::vector<Overlay::Stroke>{
                    {at - reach, at + reach, red, 3, false},
                    {at - rise, at + rise, red, 3, false},
                };
            };

            Picture bare = picture({});
            CHECK(differ(bare, picture({}, line(-0.01))).value().worst == 0);
            CHECK(differ(bare, picture({}, line(0.01))).value().worst > 100);
        }
    }
}


// The line is half a metre right of the camera and a metre under it, and reaches 10 m each way.
TEST_CASE_FIXTURE(Marked, "a line from in front of the camera to behind it "
                          "is drawn up to the picture's edge" *
                              doctest::skip(!gpu())) {
    open();

    Picture under = picture(ahead(), {{{0.5, -1, -10}, {0.5, -1, 10}, red, 3}});

    CHECK(colour(under, 59, 53) == pureRed);
    CHECK(colour(under, 68, height - 1) == pureRed);
    CHECK(colour(under, middle, 10) == blank);
    CHECK(colour(under, 32, height - 1) == blank);

    Picture aside = picture(ahead(), {{{0, 0, -2}, {8, 0, 1}, red, 3}});
    CHECK(colour(aside, width - 1, centre) == pureRed);
}


TEST_CASE_FIXTURE(Marked, "a line the camera can't see draws nothing" * doctest::skip(!gpu())) {
    open();
    Picture bare = picture(ahead());

    const std::pair<const char*, Overlay::Stroke> lines[]{
        {"wholly behind", {{-1, -1, 1}, {1, 1, 5}, red, 3}},
        {"short of nearest", {{-1, 0, -0.05}, {1, 0, -0.05}, red, 3}},
        {"beyond farthest", {{-500, 0, -2000}, {500, 0, -2000}, red, 3}},
        {"off to one side", {{10, 0, -2}, {20, 0, -5}, red, 3}},
    };

    for (const auto& [where, line] : lines) {
        CAPTURE(where);
        CHECK(differ(bare, picture(ahead(), {line})).value().worst == 0);
    }
}


TEST_CASE_FIXTURE(Marked, "a line shows in a level with no meshes" * doctest::skip(!gpu())) {
    open();

    for (Layer layer : {Layer::lit, Layer::colour, Layer::normal}) {
        Picture seen = picture(ahead(), {{{-2, 0, -5}, {2, 0, -5}, red, 3}}, layer);
        CHECK(colour(seen, middle, centre) == pureRed);
    }
}


TEST_CASE_FIXTURE(Marked, "the object at each pixel is the same "
                          "with an overlay as without" *
                              doctest::skip(!gpu())) {
    block({0, 0, -4}, {2, 1, 1});
    open();

    picture(ahead());
    auto without = ids();
    picture(ahead(), {{{-3, 0, -2}, {3, 0, -2}, red, 9}, {{-3, 1, -6}, {3, -1, -6}, red, 9}});

    CHECK(ids() == without);
}


TEST_CASE_FIXTURE(Marked, "a line 100 km out looks as it does "
                          "beside the origin" *
                              doctest::skip(!gpu())) {
    Id box = block({0, 0, -4}, {1, 1, 1});
    open();

    // Partly behind the box, and partly beside it.
    auto at = [](double x) {
        Vec3 from{x - 3.1, -1.3, -6};
        Vec3 to{x + 2.7, 1.1, -5};
        return std::vector<Overlay::Stroke>{{from, to, red, 3}};
    };
    View view = ahead();
    Picture here = picture(view, at(0));

    level.world.edit<Transform>(box)->position[0] = 100000;
    view.position.x = 100000;
    Picture there = picture(view, at(100000));

    CHECK(differ(here, there).value().worst <= 1);
}


// Four 10 m boxes meet under the camera, with their tops at height 0.
TEST_CASE_FIXTURE(Marked, "a camera level with a box's top corner "
                          "still tests a line against that box" *
                              doctest::skip(!gpu())) {
    for (double x : {-5.0, 5.0}) {
        for (double z : {-5.0, 5.0}) {
            block({x, -0.1, z}, {10, 0.2, 10});
        }
    }
    open(501, 361);
    View view = standing(1.6, 0);
    view.angle = 60;
    Picture bare = picture(view);

    std::vector<Overlay::Stroke> under{{{-1, -0.05, -5}, {1, -0.05, -5}, red, 3, false},
                                       {{0.5, -0.05, -3}, {0.5, -0.05, -8}, red, 3, false}};
    CHECK(differ(bare, picture(view, under)).value().worst == 0);

    std::vector<Overlay::Stroke> on{
        {{-1, 0, -5}, {1, 0, -5}, red, 3},
        {{0.5, 0, -3}, {0.5, 0, -8}, red, 3},
    };
    Picture whole = picture(view, on);
    CHECK(differ(whole, picture(view, seeThrough(on, false))).value().worst == 0);
}


// Makes room-outline.png for a person to judge: the sample room with three axis lines at the middle
// of its table. It's skipped so that no run writes over the picture. gpuTests.exe takes it again
// when it's given --no-skip and this case's name as --test-case.
TEST_CASE("the picture of the sample room with lines at its table" * doctest::skip()) {
    Quiet quiet;
    Level level(repository() / "samples/room");
    auto looking = view(level.world, level.load());
    REQUIRE(looking.ok());

    auto renderer = opened(level);
    REQUIRE(renderer.ok());
    renderer.value()->refresh(level.world);
    auto eye = renderer.value()->eye(1280, 720);
    REQUIRE(eye != nullptr);

    // The gizmo's three colours, from the table's middle.
    Vec3 table{0, 0.75, -1};
    Overlay overlay;
    overlay.strokes = {
        {table, table + Vec3{0.9, 0, 0}, {245 / 255.f, 109 / 255.f, 103 / 255.f}, 2},
        {table, table + Vec3{0, 0.9, 0}, {124 / 255.f, 203 / 255.f, 82 / 255.f}, 2},
        {table, table + Vec3{0, 0, 0.9}, {103 / 255.f, 150 / 255.f, 248 / 255.f}, 2},
    };
    REQUIRE(renderer.value()->draw(*eye, looking.value(), overlay).ok());

    auto drawn = renderer.value()->read(*eye);
    REQUIRE(drawn.ok());
    save(drawn.value(), "docs/pictures/stage-1/27/room-outline.png");
}
