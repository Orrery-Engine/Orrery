// A card that's taken away while a renderer is using it. lose does it with Direct3D's own call,
// and from then on the renderer has to say so and leave the card alone.
#include "gpu.h"

#include "render/device.h"
#include "render/renderer.h"
#include "window/window.h"

#include <memory>

using namespace orrery;
using namespace orrery::render;
using orrery::window::Window;


namespace {

const doctest::skip needsBoth(!gpu() || !Window::possible());


// A renderer with a box in front of it, and the card taken from it when a test asks.
struct Doomed {
    // Ahead of the renderer, so that it looks after the renderer has closed.
    Quiet quiet;
    Level level;
    Id box;
    std::unique_ptr<Renderer> renderer;

    Doomed() {
        box = level.box(level.red(), {{1, 0.5, -4}});
        reopen();
    }

    // Opens a renderer in place of any there is, with the level read.
    void reopen() {
        renderer.reset();
        auto made = opened(level);
        REQUIRE(made.ok());
        renderer = std::move(made.value());
        renderer->refresh(level.world);
    }

    // Direct3D says nothing about being told to do this, so anything Quiet hears afterwards comes
    // of going to a card that has gone.
    void lose() { direct3d::lose(*renderer); }
};


std::unique_ptr<Window> open() {
    auto window = Window::open("Orrery test", 330, 200);
    REQUIRE(window.ok());
    return std::move(window.value());
}


// Checks that a call gave the words for a card that has gone.
template <typename Value> void gone(const Result<Value>& result) {
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().code == "notFound");
    CHECK(result.error().path == "gpu");
    CHECK(result.error().detail == "The graphics card was reset or taken away. Start this again.");
}

} // namespace


TEST_CASE("a renderer whose GPU has gone says so on every call" * needsBoth) {
    Doomed doomed;
    auto window = open();
    auto eye = doomed.renderer->eye(330, 200);
    REQUIRE(eye != nullptr);
    REQUIRE(doomed.renderer->draw(*eye, {}).ok());
    REQUIRE(doomed.renderer->show(*window, *eye).ok());

    doomed.lose();
    Renderer& renderer = *doomed.renderer;

    renderer.refresh(doomed.level.world);
    renderer.changed(doomed.level.world, std::vector{doomed.box});
    CHECK(renderer.eye(330, 200) == nullptr);

    gone(renderer.draw(*eye, {}));
    gone(renderer.read(*eye));
    gone(renderer.ids(*eye));
    gone(renderer.capture({}, 330, 200));
    gone(renderer.show(*window, *eye));
    gone(renderer.reload());
    gone(begin(renderer, *window));
    gone(present(renderer, *window));

    // A side too short is still the caller's mistake.
    auto narrow = renderer.capture({}, 1, 200);
    REQUIRE_FALSE(narrow.ok());
    CHECK(narrow.error().code == "range");
}


// With a shader to make again, reload has work it mustn't start on a card that has gone.
TEST_CASE("a changed shader isn't made again on a GPU that has gone" * needsBoth) {
    // A folder of shaders that can be changed, named ahead of the renderer that reads it.
    Temporary copy(L"orrery lost shaders");
    std::filesystem::copy(direct3d::shaders(), copy.path);
    Named named(copy.path);
    Doomed doomed;

    doomed.lose();
    std::ofstream(copy.path / "surface.slang", std::ios::app) << "\n// changed\n";
    gone(doomed.renderer->reload());
}


TEST_CASE("a GPU lost between begin and present is said by present" * needsBoth) {
    Doomed doomed;
    auto window = open();
    REQUIRE(begin(*doomed.renderer, *window).ok());

    doomed.lose();
    gone(present(*doomed.renderer, *window));
}


// Closing waits for the card to finish, and a card that has gone never will.
TEST_CASE("a renderer with an eye and a window closes after its GPU has gone" * needsBoth) {
    Doomed doomed;
    auto window = open();
    auto eye = doomed.renderer->eye(330, 200);
    REQUIRE(eye != nullptr);
    REQUIRE(doomed.renderer->draw(*eye, {}).ok());
    REQUIRE(doomed.renderer->show(*window, *eye).ok());

    doomed.lose();
    eye.reset();
    doomed.renderer.reset();
    CHECK(direct3d::chains() == 0);
}


// The card goes while it's still drawing, and closing frees what it was drawing with. A wall that
// fills the picture, with a sun on it, keeps the card busy: every pixel sends a shadow ray.
TEST_CASE("a renderer closes when its GPU goes in the middle of a frame" * doctest::skip(!gpu())) {
    Doomed doomed;
    Level& level = doomed.level;
    level.box(level.grey(), {{0, 0, -6}, {0, 0, 0, 1}, {30, 30, 1}});

    Id sun = Id::make(Id::Kind::object, level.random);
    REQUIRE(level.world.create(sun, "sun", {}).ok());
    REQUIRE(level.world.add(sun, "transform").ok());
    REQUIRE(level.world.add(sun, "light").ok());
    level.world.edit<Light>(sun)->kind = 2;
    doomed.renderer->refresh(level.world);

    auto eye = doomed.renderer->eye(512, 512);
    REQUIRE(eye != nullptr);
    REQUIRE(doomed.renderer->draw(*eye, {}).ok());

    doomed.lose();
    eye.reset();
    doomed.renderer.reset();
}


TEST_CASE("a renderer opened after one lost its GPU draws a picture" * doctest::skip(!gpu())) {
    Doomed doomed;
    auto before = doomed.renderer->capture({}, 330, 200, Layer::colour);
    REQUIRE(before.ok());

    doomed.lose();
    doomed.reopen();

    auto after = doomed.renderer->capture({}, 330, 200, Layer::colour);
    REQUIRE(after.ok());
    CHECK(after.value().pixels == before.value().pixels);
}
