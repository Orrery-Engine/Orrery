// A sun on a level and the shadows it traces. What's expected is worked out here from the lighting
// sums in Appendix B of the glTF 2.0 specification, with none of the renderer's own code.
#include "gpu.h"

#include "render/renderer.h"
#include "world/view.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

using namespace orrery;
using namespace orrery::render;


namespace {

// Pixels in a picture. The width isn't a multiple of 64, so that the card pads its rows, and both
// sides are odd, so that a pixel sits exactly in the middle.
constexpr int width = 501;
constexpr int height = 361;
constexpr int middle = width / 2;
constexpr int centre = height / 2;

// Metres up the camera that looks straight down is, and the EV100 every picture is taken at.
constexpr double up = 4.5;
constexpr double exposure = 14;

// Lux, which puts a grey floor under a sun half way up the sky in the middle of the range.
constexpr double bright = 50000;


// Metres of floor that one pixel covers from straight above, with a view 60 degrees high.
double pixel() { return 2 * up * std::tan(std::numbers::pi / 6) / height; }


// The camera over this point of the floor, looking down with -Z at the top of its picture.
View above(double x, double z = 0) {
    View view{{x, up, z}, about({1, 0, 0}, -90)};
    view.exposure = exposure;
    return view;
}


// The way to a sun this many degrees above the floor. Azimuth 0 is toward +Z and 90 toward +X.
Vec3 toward(double azimuth, double elevation) {
    double turn = azimuth * radiansPerDegree;
    double rise = elevation * radiansPerDegree;
    return {std::cos(rise) * std::sin(turn), std::sin(rise), std::cos(rise) * std::cos(turn)};
}


// A turn that puts a sun there, as a light shines along its own -Z.
void aim(Transform& transform, double azimuth, double elevation) {
    Quat turn = about({0, 1, 0}, azimuth) * about({1, 0, 0}, -elevation);
    transform.rotation[0] = turn.x;
    transform.rotation[1] = turn.y;
    transform.rotation[2] = turn.z;
    transform.rotation[3] = turn.w;
}


// The light one sun sends to the eye off a surface, linear and already exposed. This is Appendix B
// with a roughness of 1 and no metal.
Vec3 sums(Vec3 base, Vec3 normal, Vec3 eye, Vec3 sun, double lux, Vec3 tint = {1, 1, 1}) {
    double alpha = 1; // roughness squared
    double square = alpha * alpha;
    Vec3 half = unit(eye + sun);
    double facing = dot(normal, sun);
    double seen = std::abs(dot(normal, eye));
    double level = dot(normal, half);

    double spread = level * level * (square - 1) + 1;
    double distribution = square / (std::numbers::pi * spread * spread);
    double fromSun = std::sqrt(seen * seen * (1 - square) + square);
    double fromEye = std::sqrt(facing * facing * (1 - square) + square);
    double visibility = 0.5 / (facing * fromSun + seen * fromEye);
    double fresnel = 0.04 + 0.96 * std::pow(1 - std::abs(dot(eye, half)), 5);

    double highlight = fresnel * visibility * distribution;
    double diffuse = (1 - fresnel) / std::numbers::pi;
    double arriving = lux * std::max(facing, 0.0) / (1.2 * std::pow(2, exposure));

    return {
        (diffuse * base.x + highlight) * arriving * tint.x,
        (diffuse * base.y + highlight) * arriving * tint.y,
        (diffuse * base.z + highlight) * arriving * tint.z,
    };
}


// Linear light as the bytes of a picture, clipped and along the sRGB curve.
std::vector<int> encoded(Vec3 light) {
    std::vector<int> bytes;
    for (double each : {light.x, light.y, light.z}) {
        double linear = std::min(each, 1.0);
        double high = 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
        double curved = linear <= 0.0031308 ? linear * 12.92 : high;
        bytes.push_back(int(std::lround(curved * 255)));
    }

    return bytes;
}


void checkNear(const Picture& picture, int x, int y, const std::vector<int>& wanted) {
    auto got = colour(picture, x, y);
    CAPTURE(x);
    CAPTURE(y);
    CAPTURE(got[0]);
    CAPTURE(got[1]);
    CAPTURE(got[2]);
    CAPTURE(wanted[0]);
    CAPTURE(wanted[1]);
    CAPTURE(wanted[2]);

    for (int channel = 0; channel < 3; channel++) {
        CHECK(std::abs(got[channel] - wanted[channel]) <= 2);
    }
}


const std::vector<int> black{0, 0, 0};
const std::vector<int> blank{13, 13, 15};


// A level with a renderer on it, drawing the light into one eye.
struct Lit {
    // Ahead of the renderer, so that it looks after the renderer has closed.
    Quiet quiet;
    Level level;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<Eye> eye;

    void open() {
        auto made = opened(level);
        REQUIRE(made.ok());
        renderer = std::move(made.value());
        eye = renderer->eye(width, height);
        REQUIRE(eye != nullptr);
    }

    // The room's box with another colour, given as linear red, green and blue.
    Id painted(const std::string& name, Vec3 base) {
        std::string text = slurp(repository() / "tests/gpu/models/red.gltf");
        auto start = text.find('[', text.find("baseColorFactor"));
        auto end = text.find(']', start);
        REQUIRE(end != std::string::npos);

        using std::to_string;
        auto factor = "[" + to_string(base.x) + ", " + to_string(base.y) + ", " + to_string(base.z);
        factor += ", 1";
        text.replace(start, end - start, factor);
        return level.model(name, text);
    }

    // A floor whose top is at height 0, this many metres each way.
    Id floor(Id model, double size = 20, Vec3 at = {}) {
        return level.box(model, {{at.x, at.y - 0.1, at.z}, {0, 0, 0, 1}, {size, 0.2, size}});
    }

    // A sun, with nothing but a place to stand and a light.
    Id sun(double azimuth, double elevation, double lux = bright, Id parent = {}) {
        Id id = Id::make(Id::Kind::object, level.random);
        REQUIRE(level.world.create(id, "sun", parent).ok());
        REQUIRE(level.world.add(id, "transform").ok());
        REQUIRE(level.world.add(id, "light").ok());

        aim(*level.world.edit<Transform>(id), azimuth, elevation);
        Light& light = *level.world.edit<Light>(id);
        light.kind = 2;
        light.lux = lux;
        return id;
    }

    // Draws what the renderer holds as it is.
    Picture drawn(const View& view, Layer layer = Layer::light) {
        REQUIRE(renderer->draw(*eye, view, {}, layer).ok());

        auto read = renderer->read(*eye);
        REQUIRE(read.ok());
        return read.value();
    }

    // Refreshes from the world, then draws.
    Picture picture(const View& view, Layer layer = Layer::light) {
        renderer->refresh(level.world);
        return drawn(view, layer);
    }

    std::vector<Id> ids() {
        auto found = renderer->ids(*eye);
        REQUIRE(found.ok());
        return found.value();
    }

    // Where the floor's shadow starts and ends along the middle row, in metres of x, for a camera
    // over (from, 0). Only the floor's own pixels count.
    std::pair<double, double> shadow(const Picture& picture, Id floor, double from) {
        auto seen = ids();
        int first = width;
        int last = -1;
        int count = 0;

        for (int x = 0; x < width; x++) {
            if (seen[centre * width + x] == floor && colour(picture, x, centre) == black) {
                first = std::min(first, x);
                last = x;
                count++;
            }
        }

        REQUIRE(count > 0);
        // One run of pixels, so that a speckle of black elsewhere isn't taken for an edge.
        CHECK(count == last - first + 1);

        return {from + (first - width / 2.0) * pixel(), from + (last + 1 - width / 2.0) * pixel()};
    }

    // A table and a crate on a floor under a low sun. Gives back the table, which its five boxes
    // are under.
    Id furnish() {
        // A mid grey floor, so that both things stand out from it.
        floor(painted("floor.gltf", {0.35, 0.33, 0.3}), 60);
        Id box = level.grey();

        // A table 1.4 m by 0.8 m and 0.75 m high, with a top 4 cm thick on legs 6 cm square.
        Vec3 table{-0.9, 0, -0.1};
        Id whole = level.box(Id{}, {});
        level.box(box, {{table.x, 0.73, table.z}, {0, 0, 0, 1}, {1.4, 0.04, 0.8}}, whole);
        for (double across : {-0.64, 0.64}) {
            for (double along : {-0.34, 0.34}) {
                Vec3 leg{table.x + across, 0.355, table.z + along};
                level.box(box, {{leg.x, leg.y, leg.z}, {0, 0, 0, 1}, {0.06, 0.71, 0.06}}, whole);
            }
        }

        // The room's crate, 60 cm each way and turned a little. Its picture isn't read until
        // job 23.
        auto picture = repository() / "samples/room/models/crate.png";
        std::filesystem::copy_file(picture, level.folder.path / "models/crate.png");
        auto text = slurp(repository() / "samples/room/models/crate.gltf");
        Id crate = level.model("crate.gltf", text);
        Quat turn = about({0, 1, 0}, 20);
        level.box(crate, {{0.95, 0.3, 1.25}, {turn.x, turn.y, turn.z, turn.w}, {0.6, 0.6, 0.6}});

        // Low on the left, so that the shadows fall clear of what throws them, and warm as a low
        // sun is.
        Id low = sun(-65, 22, 100000);
        Light& light = *level.world.edit<Light>(low);
        light.colour[1] = 0.93;
        light.colour[2] = 0.82;
        return whole;
    }

    // Draws what's been furnished, with this on top, and saves it.
    void photograph(const Overlay& overlay, const std::filesystem::path& where) {
        open();
        auto wide = renderer->eye(1280, 720);
        REQUIRE(wide != nullptr);

        // Well above and back, so that both shadows are seen whole against floor, and on the
        // side the sun is on, so that lit faces are seen.
        Vec3 stand{1.1, 3.0, 5.4};
        Vec3 sight = Vec3{0.45, 0.15, 0.15} - stand;
        double yaw = std::atan2(-sight.x, -sight.z) / radiansPerDegree;
        double pitch = std::atan2(sight.y, std::hypot(sight.x, sight.z)) / radiansPerDegree;
        View view{stand, about({0, 1, 0}, yaw) * about({1, 0, 0}, pitch)};
        view.angle = 28;
        view.exposure = 14.6;

        renderer->refresh(level.world);
        REQUIRE(renderer->draw(*wide, view, overlay).ok());
        auto drawn = renderer->read(*wide);
        REQUIRE(drawn.ok());
        save(drawn.value(), where);
    }
};


// The column of the picture that shows the floor at x, for a camera over (from, 0).
int column(double x, double from = 0) { return int((x - from) / pixel() + width / 2.0); }


// The row that shows the floor at z, for a camera over (x, 0).
int row(double z) { return int(z / pixel() + height / 2.0); }

} // namespace


// The blue is dim enough that the highlight is more than a third of what's seen.
TEST_CASE_FIXTURE(Lit, "a floor under a sun is as bright as the sums say" * doctest::skip(!gpu())) {
    Vec3 base{0.8, 0.4, 0.02};
    Id ground = floor(painted("floor.gltf", base));
    sun(-90, 45);
    open();

    auto wanted = encoded(sums(base, {0, 1, 0}, {0, 1, 0}, toward(-90, 45), bright));

    Picture light = picture(above(0));
    checkNear(light, middle, centre, wanted);
    checkNear(drawn(above(0), Layer::lit), middle, centre, wanted);

    // A ray that met the floor it left would leave black specks.
    auto seen = ids();
    int specks = 0;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            specks += seen[y * width + x] == ground && colour(light, x, y) == black;
        }
    }
    CHECK(specks == 0);
}


// Looking low toward a low sun, Fresnel lifts the highlight to about two thirds of what's seen.
TEST_CASE_FIXTURE(Lit, "a floor seen toward a low sun "
                       "shines as the sums say" *
                           doctest::skip(!gpu())) {
    Vec3 base{0.8, 0.4, 0.02};
    floor(painted("floor.gltf", base));
    sun(180, 10);
    open();

    View view{{0, 0.5, 3}, about({1, 0, 0}, -std::atan2(0.5, 3) / radiansPerDegree)};
    view.exposure = exposure;
    auto wanted = encoded(sums(base, {0, 1, 0}, unit(Vec3{0, 0.5, 3}), toward(180, 10), bright));

    checkNear(picture(view), middle, centre, wanted);
}


// The sun is to the west, and the box's top edge on the far side from it throws the shadow's end.
// That face is at x = 0.5, so the end is at 0.5 plus the box's height over the tangent of the sun's
// angle.
TEST_CASE_FIXTURE(Lit, "a sun's shadow is as long as its angle says" * doctest::skip(!gpu())) {
    Id ground = floor(level.grey());
    level.box(level.red(), {{0, 0.5, 0}});
    Id west = sun(-90, 45);
    open();

    for (double elevation : {45.0, 30.0}) {
        CAPTURE(elevation);
        aim(*level.world.edit<Transform>(west), -90, elevation);

        auto [start, end] = shadow(picture(above(1)), ground, 1);

        double length = 1 / std::tan(elevation * radiansPerDegree);
        CHECK(std::abs(start - 0.5) <= 2 * pixel());
        CHECK(std::abs(end - (0.5 + length)) <= 2 * pixel());
    }
}


TEST_CASE_FIXTURE(Lit, "the floor inside a box's shadow is black" * doctest::skip(!gpu())) {
    Id ground = floor(level.grey());
    level.box(level.red(), {{0, 0.5, 0}});
    sun(-90, 45);
    open();

    Picture seen = picture(above(0));

    CHECK(ids()[centre * width + column(1)] == ground);
    CHECK(colour(seen, column(1), centre) == black);
}


TEST_CASE_FIXTURE(Lit, "turning the sun turns the shadow" * doctest::skip(!gpu())) {
    floor(level.grey());
    level.box(level.red(), {{0, 0.5, 0}});
    Id turning = sun(-90, 45);
    open();

    Picture west = picture(above(0));
    CHECK(colour(west, column(1), centre) == black);
    CHECK(colour(west, column(-1), centre) != black);

    aim(*level.world.edit<Transform>(turning), 90, 45);
    renderer->changed(level.world, std::vector<Id>{turning});
    Picture east = drawn(above(0));

    CHECK(colour(east, column(-1), centre) == black);
    CHECK(colour(east, column(1), centre) != black);
}


TEST_CASE_FIXTURE(Lit, "a mesh added after the first frame "
                       "casts a shadow in the next" *
                           doctest::skip(!gpu())) {
    floor(level.grey());
    Id red = level.red();
    sun(-90, 45);
    open();
    CHECK(colour(picture(above(0)), column(1), centre) != black);

    Id first = level.box(red, {{0, 0.5, 0}});
    CHECK(colour(picture(above(0)), column(1), centre) == black);

    level.world.destroy(first);
    renderer->changed(level.world, std::vector<Id>{first});
    CHECK(colour(drawn(above(0)), column(1), centre) != black);

    Id second = level.box(red, {{0, 0.5, 0}});
    renderer->changed(level.world, std::vector<Id>{second});
    CHECK(colour(drawn(above(0)), column(1), centre) == black);
}


TEST_CASE_FIXTURE(Lit, "a scene with no light is black" * doctest::skip(!gpu())) {
    floor(level.grey(), 3);
    level.box(level.red(), {{0, 0.5, 0}});
    open();

    Picture seen = picture(above(0));
    auto objects = ids();

    int wrong = 0;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            wrong += colour(seen, x, y) != (objects[y * width + x] ? black : blank);
        }
    }
    CHECK(wrong == 0);
    CHECK(objects[0] == Id{});
    CHECK(objects[centre * width + middle]);
}


// The room has a lamp and no sun, and lamps don't light anything until job 49.
TEST_CASE("the sample room shows its flat colours while it has no sun" * doctest::skip(!gpu())) {
    Quiet quiet;
    Level level(repository() / "samples/room");
    auto looking = view(level.world, level.load());
    REQUIRE(looking.ok());

    auto renderer = opened(level);
    REQUIRE(renderer.ok());
    renderer.value()->refresh(level.world);

    auto lit = renderer.value()->capture(looking.value(), width, height, Layer::lit);
    auto flat = renderer.value()->capture(looking.value(), width, height, Layer::colour);
    REQUIRE(lit.ok());
    REQUIRE(flat.ok());

    CHECK(differ(lit.value(), flat.value()).value().worst == 0);
    CHECK(colour(lit.value(), middle, centre) != black);
    CHECK(colour(lit.value(), middle, centre) != blank);
}


// Nothing is culled, so a sheet's back shows too. The mirrored ones wind the other way round, which
// tells the card's idea of a front face apart from where the face is.
TEST_CASE_FIXTURE(Lit, "a sheet is lit on the side the camera "
                       "sees, and only from that side" *
                           doctest::skip(!gpu())) {
    auto text = slurp(repository() / "tests/gpu/models/sheet.gltf");
    Id sheet = level.box(level.model("sheet.gltf", text), {{0, 0, -3}});
    Id facing = sun(0, 0);
    open();

    View view;
    view.exposure = exposure;
    Vec3 base{0.8, 0.8, 0.8};
    auto wanted = encoded(sums(base, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, bright));

    const std::pair<const char*, Transform> ways[]{
        {"from the front", {{0, 0, -3}}},
        {"from the back", {{0, 0, -3}, {0, 1, 0, 0}}},
        {"mirrored", {{0, 0, -3}, {0, 0, 0, 1}, {-1, 1, 1}}},
        {"mirrored front to back", {{0, 0, -3}, {0, 0, 0, 1}, {1, 1, -1}}},
    };

    for (const auto& [way, transform] : ways) {
        CAPTURE(way);
        *level.world.edit<Transform>(sheet) = transform;

        aim(*level.world.edit<Transform>(facing), 0, 0);
        checkNear(picture(view), middle, centre, wanted);
        checkNear(drawn(view, Layer::normal), middle, centre, {128, 128, 255});

        aim(*level.world.edit<Transform>(facing), 180, 0);
        CHECK(colour(picture(view), middle, centre) == black);
    }
}


TEST_CASE_FIXTURE(Lit, "a coloured sun lights the floor in its colour" * doctest::skip(!gpu())) {
    Vec3 base{0.8, 0.8, 0.8};
    floor(level.grey());
    Id tinted = sun(-90, 45);
    Light& light = *level.world.edit<Light>(tinted);
    light.colour[0] = 1;
    light.colour[1] = 0.5;
    light.colour[2] = 0.1;
    open();

    auto wanted = encoded(sums(base, {0, 1, 0}, {0, 1, 0}, toward(-90, 45), bright, {1, 0.5, 0.1}));

    checkNear(picture(above(0)), middle, centre, wanted);
}


// The second sun comes after the first frame, so the list of suns has to grow. It's on the other
// side of the box, so the shadow of the first is lit by the second alone.
TEST_CASE_FIXTURE(Lit, "two suns add up" * doctest::skip(!gpu())) {
    Vec3 base{0.8, 0.8, 0.8};
    floor(level.grey());
    level.box(level.red(), {{0, 0.5, 0}});
    sun(-90, 45, 20000);
    open();
    picture(above(0));

    sun(90, 45, 30000);
    Picture seen = picture(above(0));

    // Beside the box, at z = 2, both reach the floor.
    Vec3 there = unit(Vec3{0, up, -2});
    Vec3 west = sums(base, {0, 1, 0}, there, toward(-90, 45), 20000);
    Vec3 east = sums(base, {0, 1, 0}, there, toward(90, 45), 30000);
    Vec3 both = west + east;

    checkNear(seen, middle, row(2), encoded(both));
    Vec3 shaded = unit(Vec3{-1, up, 0});
    Vec3 alone = sums(base, {0, 1, 0}, shaded, toward(90, 45), 30000);
    checkNear(seen, column(1), centre, encoded(alone));
    CHECK(encoded(both) != encoded(east));
}


TEST_CASE_FIXTURE(Lit, "a sun turned by its parent, made a lamp or "
                       "deleted is right after changed" *
                           doctest::skip(!gpu())) {
    floor(level.grey());
    level.box(level.red(), {{0, 0.5, 0}});
    Id parent = level.box(Id{}, {});
    Id child = sun(-90, 45, bright, parent);
    open();
    CHECK(colour(picture(above(0)), column(1), centre) == black);

    Transform& turn = *level.world.edit<Transform>(parent);
    turn.rotation[1] = 1;
    turn.rotation[3] = 0;
    renderer->changed(level.world, std::vector<Id>{parent});
    Picture turned = drawn(above(0));
    CHECK(colour(turned, column(-1), centre) == black);
    CHECK(colour(turned, column(1), centre) != black);

    level.world.edit<Light>(child)->kind = 0;
    renderer->changed(level.world, std::vector<Id>{child});
    CHECK(colour(drawn(above(0)), column(1), centre) == black);

    level.world.edit<Light>(child)->kind = 2;
    renderer->changed(level.world, std::vector<Id>{child});
    CHECK(colour(drawn(above(0)), column(1), centre) != black);

    level.world.destroy(child);
    renderer->changed(level.world, std::vector<Id>{child});
    CHECK(colour(drawn(above(0)), column(1), centre) == black);
}


// The eye's first frame is drawn with room for two objects in the list the rays search.
TEST_CASE_FIXTURE(Lit, "an eye drawn before the scene grew "
                       "shows the new shadows" *
                           doctest::skip(!gpu())) {
    floor(level.grey());
    Id red = level.red();
    level.box(red, {{0, 0.5, 0}});
    sun(-90, 45);
    open();
    picture(above(0));

    for (int step = 0; step < 20; step++) {
        level.box(red, {{8, 0.5, step - 10.0}});
    }
    level.box(red, {{0, 0.5, 2}});
    Picture seen = picture(above(0));

    CHECK(colour(seen, column(1), row(2)) == black);
    CHECK(colour(seen, column(1), centre) == black);
}


// A sheet standing edge on to the sun throws no shadow, so the floor lights up once it has taken
// the box's place. The floor is looked at a little off the sheet's own plane.
TEST_CASE_FIXTURE(Lit, "a model exported again casts the "
                       "shadow of its new shape" *
                           doctest::skip(!gpu())) {
    floor(level.grey());
    Id model = level.red();
    level.box(model, {{0, 0.5, 0}});
    sun(-90, 45);
    open();
    CHECK(colour(picture(above(0)), column(1), row(0.2)) == black);

    auto sheet = slurp(repository() / "tests/gpu/models/sheet.gltf");
    std::ofstream(level.folder.path / "models/red.gltf", std::ios::binary) << sheet;
    level.models.changed(model);
    REQUIRE(level.models.wait(model).ok());

    CHECK(colour(picture(above(0)), column(1), row(0.2)) != black);
}


TEST_CASE_FIXTURE(Lit, "a shadow 100 km out looks as it "
                       "does at the origin" *
                           doctest::skip(!gpu())) {
    Id ground = floor(level.grey());
    Id box = level.box(level.red(), {{0, 0.5, 0}});
    sun(-90, 45);
    open();
    Picture here = picture(above(1));

    level.world.edit<Transform>(ground)->position[0] = 100000;
    level.world.edit<Transform>(box)->position[0] = 100000;
    Picture there = picture(above(100001));

    auto [start, end] = shadow(there, ground, 1);
    CHECK(std::abs(start - 0.5) <= 2 * pixel());
    CHECK(std::abs(end - 1.5) <= 2 * pixel());
    CHECK(differ(here, there).value().worst <= 1);
}


TEST_CASE_FIXTURE(Lit, "a mirrored or stretched box casts "
                       "the shadow of its shape" *
                           doctest::skip(!gpu())) {
    Id ground = floor(level.grey());
    Id box = level.box(level.red(), {});
    sun(-90, 45);
    open();

    const std::pair<Vec3, double> shapes[]{
        {{-1, 1, 1}, 1.5},
        {{1, 2, 1}, 2.5},
        {{-1, 2, -1}, 2.5},
    };

    for (const auto& [scale, wanted] : shapes) {
        CAPTURE(scale.x);
        CAPTURE(scale.y);
        CAPTURE(scale.z);
        Transform shaped{{0, scale.y / 2, 0}, {0, 0, 0, 1}, {scale.x, scale.y, scale.z}};
        *level.world.edit<Transform>(box) = shaped;

        auto [start, end] = shadow(picture(above(1)), ground, 1);

        CHECK(std::abs(start - 0.5) <= 2 * pixel());
        CHECK(std::abs(end - wanted) <= 2 * pixel());
    }
}


// Makes sun.png, a table and a crate on a floor under a low sun, for a person to judge. It's
// skipped so that no run writes over the picture. gpuTests.exe takes it again when it's given
// --no-skip and this case's name as --test-case.
TEST_CASE_FIXTURE(Lit, "the picture of a table and a crate under a low sun" * doctest::skip()) {
    furnish();
    photograph({}, "docs/pictures/stage-1/22/sun.png");
}


// Makes sun-outline.png, the same with the table outlined and a grid of lines a metre apart on the
// floor. Skipped and taken as the one above is.
TEST_CASE_FIXTURE(Lit, "the picture of an outlined table on a grid" * doctest::skip()) {
    Overlay grid;
    grid.outlines = {{furnish(), {109 / 255.f, 176 / 255.f, 1}}};
    for (double each = -6; each <= 6; each++) {
        Colour white{1, 1, 1, 0.35f};
        grid.strokes.push_back({{each, 0, -6}, {each, 0, 6}, white, 1, false});
        grid.strokes.push_back({{-6, 0, each}, {6, 0, each}, white, 1, false});
    }

    photograph(grid, "docs/pictures/stage-1/27/sun-outline.png");
}
