// The renderer's pipelines on a card: what they draw, where their shaders are read from, and making
// them again when a shader changes. Compiling with no card is in tests/unit/shader.cpp.
#include "gpu.h"

#include "render/pipeline.h"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::render;

namespace disk = std::filesystem;


// Takes a capture of this size and looks at the middle, where the box is, and at a corner.
static void checkBox(int width, int height) {
    Quiet quiet;
    Level level;
    level.box(level.red(), {{0, 0, -3}});
    auto renderer = opened(level);
    REQUIRE(renderer.ok());
    renderer.value()->refresh(level.world);

    auto picture = renderer.value()->capture({}, width, height, Layer::colour);
    REQUIRE(picture.ok());

    CHECK(colour(picture.value(), width / 2, height / 2) == std::vector<int>{255, 0, 0});
    CHECK(colour(picture.value(), 2, 2) == std::vector<int>{13, 13, 15});
}


TEST_CASE("the box is red in the middle "
          "and blank in the top corners" *
          doctest::skip(!gpu())) {
    checkBox(64, 36);
}


// A row 64 pixels wide is exactly what Direct3D pads to, so it takes another width to see padding.
TEST_CASE("the box is where it should be "
          "when the card pads its rows" *
          doctest::skip(!gpu())) {
    checkBox(50, 20);
}


// The renderer is open before the two folders go, so a frame that asked for either would fail. The
// name has letters that Windows' narrow calls lose.
TEST_CASE("a capture works after the shaders and the cache have gone" * doctest::skip(!gpu())) {
    Quiet quiet;
    Temporary folder(L"orrery gpu sh\u00e4ders \u2603");
    Temporary kept(L"orrery gpu gone");
    disk::copy(repository() / "shaders", folder.path);
    Cache cache(kept.path);
    Level level;
    level.box(level.red(), {{0, 0, -3}});

    Named named(folder.path);
    auto renderer = opened(level, cache);
    REQUIRE(renderer.ok());
    disk::remove_all(folder.path);
    disk::remove_all(kept.path);

    renderer.value()->refresh(level.world);
    auto picture = renderer.value()->capture({}, 64, 36, Layer::colour);
    REQUIRE(picture.ok());
    CHECK(colour(picture.value(), 32, 18) == std::vector<int>{255, 0, 0});
    CHECK_FALSE(disk::exists(kept.path));
}


TEST_CASE("opening with no shaders in the folder names the folder" * doctest::skip(!gpu())) {
    Quiet quiet;
    Temporary folder(L"orrery gpu empty");
    disk::create_directories(folder.path);
    Level level;

    Named named(folder.path);
    auto renderer = opened(level);

    REQUIRE_FALSE(renderer.ok());
    CHECK(renderer.error().code == "notFound");
    CHECK(renderer.error().path == "surface.slang");
    CAPTURE(renderer.error().detail);
    CHECK(renderer.error().detail.find(platform::spell(folder.path)) != std::string::npos);
}


TEST_CASE("with ORRERY_SHADERS unset, "
          "shaders beside the program are read" *
          doctest::skip(!gpu())) {
    Quiet quiet;
    Level level;

    Named named({});
    auto renderer = opened(level);

    CHECK(renderer.ok());
}


TEST_CASE("a draw that asks for a pipeline off the list "
          "is a programmer's mistake" *
          doctest::skip(!gpu())) {
    Quiet quiet;
    auto device = direct3d::open(false);
    REQUIRE(device.ok());
    Pipelines pipelines(*device.value().nvrhi, Shaders(repository() / "shaders", shared()), {});

    CHECK_THROWS_WITH_AS(pipelines.find("outline"), doctest::Contains("outline"), std::logic_error);
}


// A renderer over a copy of the shaders folder, so that a test can save over the surface shader.
struct Edited {
    // Ahead of the renderer, so that it looks after the renderer has closed.
    Quiet quiet;
    Temporary folder{L"orrery gpu edited"};
    Level level;
    std::unique_ptr<Renderer> renderer;

    Edited() {
        disk::copy(repository() / "shaders", folder.path);
        level.box(level.red(), {{0, 0, -3}});

        Named named(folder.path);
        auto made = opened(level);
        REQUIRE(made.ok());
        renderer = std::move(made.value());
        renderer->refresh(level.world);
    }

    // Saves a shader, the surface one unless named, with one piece of its text changed for another,
    // and gives back the line it was on.
    int save(const std::string& from, const std::string& to, // the two pieces
             const char* name = "surface.slang") const {
        auto file = folder.path / name;
        std::string text = slurp(file);

        auto at = text.find(from);
        REQUIRE(at != std::string::npos);
        auto line = 1 + std::count(text.begin(), text.begin() + at, '\n');
        text.replace(at, from.size(), to);

        std::ofstream(file, std::ios::binary) << text;
        return int(line);
    }

    // The colour in the middle of the box.
    std::vector<int> middle() const {
        auto picture = renderer->capture({}, 64, 36, Layer::colour);
        REQUIRE(picture.ok());
        return colour(picture.value(), 32, 18);
    }

    // Reloads, and checks that something had changed and all of it was made.
    void reload() const {
        auto changed = renderer->reload();
        REQUIRE(changed.ok());
        CHECK(changed.value());
    }
};


// What the shader's file says, to be changed by a test. The first is in the pixel part and the last
// in the vertex part.
constexpr const char* ownText = "float4(push.colour.rgb, 1)";
constexpr const char* greenText = "float4(0, 1, 0, 1)";
constexpr const char* numberText = "index + 1";


TEST_CASE_FIXTURE(Edited, "a changed surface shader draws after a reload" * doctest::skip(!gpu())) {
    save(ownText, greenText);

    reload();
    CHECK(middle() == std::vector<int>{0, 255, 0});
}


TEST_CASE_FIXTURE(Edited, "a reload that fails "
                          "keeps the old shader drawing" *
                              doctest::skip(!gpu())) {
    int line = save(ownText, "missing");

    auto changed = renderer->reload();
    REQUIRE_FALSE(changed.ok());
    CHECK(changed.error().code == "invalid");
    CHECK(changed.error().path == "surface.slang");
    CAPTURE(changed.error().detail);
    CHECK(changed.error().detail.starts_with("surface.slang, line " + std::to_string(line) + "."));
    CHECK(middle() == std::vector<int>{255, 0, 0});
}


// The mistake is in the vertex part, which is asked for first.
TEST_CASE_FIXTURE(Edited, "a broken shader isn't tried "
                          "again until it's saved" *
                              doctest::skip(!gpu())) {
    save(numberText, "missing");

    auto first = renderer->reload();
    REQUIRE_FALSE(first.ok());
    CHECK(first.error().code == "invalid");

    auto second = renderer->reload();
    REQUIRE(second.ok());
    CHECK_FALSE(second.value());
}


TEST_CASE_FIXTURE(Edited, "two shaders broken in one save "
                          "are both told of" *
                              doctest::skip(!gpu())) {
    int first = save(ownText, "missing");
    int second = save("return push.blank", "return missing", "layer.slang");

    auto changed = renderer->reload();
    REQUIRE_FALSE(changed.ok());
    CHECK(changed.error().code == "invalid");
    CHECK(changed.error().path == "surface.slang");

    const auto& detail = changed.error().detail;
    CAPTURE(detail);
    CHECK(detail.starts_with("surface.slang, line " + std::to_string(first) + "."));
    CHECK(detail.find("\nlayer.slang, line " + std::to_string(second) + ".") != std::string::npos);

    auto next = renderer->reload();
    REQUIRE(next.ok());
    CHECK_FALSE(next.value());
}


TEST_CASE("two pipelines from one broken file say it once" * doctest::skip(!gpu())) {
    Quiet quiet;
    Temporary folder(L"orrery gpu twice");
    disk::create_directories(folder.path);
    disk::copy(repository() / "tests/gpu/shaders/unbound.slang", folder.path);

    auto device = direct3d::open(false);
    REQUIRE(device.ok());
    Listed one{"one", "unbound.slang", "vertex", "plain"};
    Listed other{"other", "unbound.slang", "vertex", "plain"};
    Pipelines pipelines(*device.value().nvrhi, Shaders(folder.path, shared()), {one, other});
    REQUIRE(pipelines.make().ok());

    std::ofstream(folder.path / "unbound.slang", std::ios::app) << "float broken = missing;\n";
    auto changed = pipelines.reload();
    REQUIRE_FALSE(changed.ok());

    const auto& detail = changed.error().detail;
    CAPTURE(detail);
    CHECK(detail.find("unbound.slang, line") != std::string::npos);
    CHECK(detail.find("unbound.slang, line") == detail.rfind("unbound.slang, line"));
}


// A pipeline whose shader reads a texture that its entry doesn't bind, so the card refuses it.
static Result<Ok> unbound(nvrhi::IDevice& device) {
    Listed listed{"unbound", "unbound.slang", "vertex", "reads"};
    Pipelines pipelines(device, Shaders(repository() / "tests/gpu/shaders", shared()), {listed});

    return pipelines.make();
}


TEST_CASE("a shader that can't be made into a pipeline is invalid" * doctest::skip(!gpu())) {
    Quiet quiet;
    auto device = direct3d::open(false);
    REQUIRE(device.ok());

    auto outcome = unbound(*device.value().nvrhi);

    // Both layers complain, as they should.
    direct3d::said();

    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "invalid");
    CHECK(outcome.error().path == "unbound.slang");
    CAPTURE(outcome.error().detail);
    CHECK(outcome.error().detail.find("engine/render/renderer.cpp") != std::string::npos);
    CHECK(outcome.error().detail.find("ORRERY_GRAPHICS_DEBUG=1") != std::string::npos);
}


// The words are Direct3D's own. NVRHI reports the failure through the same list and doesn't use
// them.
TEST_CASE("Direct3D's debug layer is heard" * doctest::skip(!gpu() || !listening())) {
    Quiet quiet;
    auto device = direct3d::open(false);
    REQUIRE(device.ok());

    CHECK_FALSE(unbound(*device.value().nvrhi).ok());

    std::string said;
    for (const auto& message : direct3d::said()) {
        said += message + "\n";
    }
    CAPTURE(said);
    CHECK(said.find("Root Signature doesn't match") != std::string::npos);
}


TEST_CASE_FIXTURE(Edited, "a mended shader draws again" * doctest::skip(!gpu())) {
    save(ownText, "missing");
    REQUIRE_FALSE(renderer->reload().ok());

    save("missing", greenText);
    reload();
    CHECK(middle() == std::vector<int>{0, 255, 0});
}


TEST_CASE_FIXTURE(Edited, "a shader put back to its first text draws" * doctest::skip(!gpu())) {
    save(ownText, greenText);
    reload();

    save(greenText, ownText);
    reload();
    CHECK(middle() == std::vector<int>{255, 0, 0});
}


TEST_CASE_FIXTURE(Edited, "a reload with nothing changed is false" * doctest::skip(!gpu())) {
    auto changed = renderer->reload();

    REQUIRE(changed.ok());
    CHECK_FALSE(changed.value());
}
