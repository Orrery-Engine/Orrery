// The renderer's pipelines on a card: what they draw, where their shaders are read from, and making
// them again when a shader changes. Compiling with no card is in tests/unit/shader.cpp.
#include "gpu.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::render;

namespace disk = std::filesystem;


// The red, green and blue of one pixel.
static std::vector<int> colour(const Picture& picture, int x, int y) {
    auto at = size_t(y * picture.width + x) * 4;
    return {picture.pixels[at], picture.pixels[at + 1], picture.pixels[at + 2]};
}


// Takes a capture of this size and looks at one pixel inside the triangle and one outside it.
static void checkTriangle(int width, int height, int x, int y) {
    Quiet quiet;
    auto renderer = opened();
    REQUIRE(renderer.ok());

    auto picture = renderer.value()->capture(width, height);
    REQUIRE(picture.ok());

    CHECK(colour(picture.value(), x, y) == std::vector<int>{255, 0, 0});
    CHECK(colour(picture.value(), 2, 2) == std::vector<int>{13, 13, 15});
}


TEST_CASE("the triangle is red in the middle "
          "and blank in the top corners" *
          doctest::skip(!gpu())) {
    checkTriangle(64, 36, 32, 24);
}


// A row 64 pixels wide is exactly what Direct3D pads to, so it takes another width to see padding.
TEST_CASE("the triangle is where it should be "
          "when the card pads its rows" *
          doctest::skip(!gpu())) {
    checkTriangle(50, 20, 25, 13);
}


// The renderer is open before the two folders go, so a frame that asked for either would fail. The
// name has letters that Windows' narrow calls lose.
TEST_CASE("a capture works after the shaders and the cache have gone" * doctest::skip(!gpu())) {
    Quiet quiet;
    Temporary folder(L"orrery gpu sh\u00e4ders \u2603");
    Temporary kept(L"orrery gpu gone");
    disk::copy(testShaders(), folder.path);
    Cache cache(kept.path);

    auto renderer = opened(folder.path, cache);
    REQUIRE(renderer.ok());
    disk::remove_all(folder.path);
    disk::remove_all(kept.path);

    auto picture = renderer.value()->capture(64, 36);
    REQUIRE(picture.ok());
    CHECK(colour(picture.value(), 32, 24) == std::vector<int>{255, 0, 0});
    CHECK_FALSE(disk::exists(kept.path));
}


// Opens over a folder with no triangle in it and checks that the refusal says where it looked.
static void checkMissing(const disk::path& named, const disk::path& looked) {
    Quiet quiet;
    auto renderer = opened(named);

    REQUIRE_FALSE(renderer.ok());
    CHECK(renderer.error().code == "notFound");
    CHECK(renderer.error().path == "triangle.slang");
    CAPTURE(renderer.error().detail);
    CHECK(renderer.error().detail.find(platform::spell(looked)) != std::string::npos);
}


TEST_CASE("opening with no triangle in the folder names the folder" * doctest::skip(!gpu())) {
    Temporary folder(L"orrery gpu empty");
    disk::create_directories(folder.path);

    checkMissing(folder.path, folder.path);
}


// The build copies the engine's shaders there, and the triangle isn't one of them.
TEST_CASE("with ORRERY_SHADERS unset, "
          "shaders beside the program are read" *
          doctest::skip(!gpu())) {
    char* self = nullptr;
    REQUIRE(_get_pgmptr(&self) == 0);

    checkMissing({}, disk::path(self).parent_path() / "shaders");
}


// A renderer over a copy of the shaders folder, so that a test can save over the triangle.
struct Edited {
    // Ahead of the renderer, so that it looks after the renderer has closed.
    Quiet quiet;
    Temporary folder{L"orrery gpu edited"};
    std::unique_ptr<Renderer> renderer;

    Edited() {
        disk::copy(testShaders(), folder.path);
        auto made = opened(folder.path);
        REQUIRE(made.ok());
        renderer = std::move(made.value());
    }

    // Saves the triangle with one piece of its text changed for another.
    void save(const std::string& from, const std::string& to) const {
        auto file = folder.path / "triangle.slang";
        std::ifstream in(file, std::ios::binary);
        std::string text(std::istreambuf_iterator<char>(in), {});
        in.close();

        auto at = text.find(from);
        REQUIRE(at != std::string::npos);
        text.replace(at, from.size(), to);

        std::ofstream(file, std::ios::binary) << text;
    }

    // The colour in the middle of the triangle.
    std::vector<int> middle() const {
        auto picture = renderer->capture(64, 36);
        REQUIRE(picture.ok());
        return colour(picture.value(), 32, 24);
    }

    // Reloads, and checks that something had changed and all of it was made.
    void reload() const {
        auto changed = renderer->reload();
        REQUIRE(changed.ok());
        CHECK(changed.value());
    }
};


// What the triangle's file says, to be changed by a test. The pixel part's colour is on line 12.
constexpr const char* redText = "float4(1, 0, 0, 1)";
constexpr const char* greenText = "float4(0, 1, 0, 1)";
constexpr const char* cornerText = "float4(corners[index], 0, 1)";


TEST_CASE_FIXTURE(Edited, "a changed shader draws after a reload" * doctest::skip(!gpu())) {
    save(redText, greenText);

    reload();
    CHECK(middle() == std::vector<int>{0, 255, 0});
}


TEST_CASE_FIXTURE(Edited, "a reload that fails "
                          "keeps the old shader drawing" *
                              doctest::skip(!gpu())) {
    save(redText, "missing");

    auto changed = renderer->reload();
    REQUIRE_FALSE(changed.ok());
    CHECK(changed.error().code == "invalid");
    CHECK(changed.error().path == "triangle.slang");
    CAPTURE(changed.error().detail);
    CHECK(changed.error().detail.starts_with("triangle.slang, line 12."));
    CHECK(middle() == std::vector<int>{255, 0, 0});
}


// The mistake is in the vertex part, which is asked for first.
TEST_CASE_FIXTURE(Edited, "a broken shader isn't tried "
                          "again until it's saved" *
                              doctest::skip(!gpu())) {
    save(cornerText, "missing");

    auto first = renderer->reload();
    REQUIRE_FALSE(first.ok());
    CHECK(first.error().code == "invalid");

    auto second = renderer->reload();
    REQUIRE(second.ok());
    CHECK_FALSE(second.value());
}


TEST_CASE_FIXTURE(Edited, "a mended shader draws again" * doctest::skip(!gpu())) {
    save(redText, "missing");
    REQUIRE_FALSE(renderer->reload().ok());

    save("missing", greenText);
    reload();
    CHECK(middle() == std::vector<int>{0, 255, 0});
}


TEST_CASE_FIXTURE(Edited, "a shader put back to its first text draws" * doctest::skip(!gpu())) {
    save(redText, greenText);
    reload();

    save(greenText, redText);
    reload();
    CHECK(middle() == std::vector<int>{255, 0, 0});
}


TEST_CASE_FIXTURE(Edited, "a reload with nothing changed is false" * doctest::skip(!gpu())) {
    auto changed = renderer->reload();

    REQUIRE(changed.ok());
    CHECK_FALSE(changed.value());
}
