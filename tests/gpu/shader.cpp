// The renderer's shaders on a card: what they draw, and where they're read from. Compiling them
// with no card is in tests/unit/shader.cpp.
#include "gpu.h"

#include <cstdlib>
#include <map>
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


TEST_CASE("the triangle is red in the middle and blank in the top corners" *
          doctest::skip(!gpu())) {
    checkTriangle(64, 36, 32, 24);
}


// A row 64 pixels wide is exactly what Direct3D pads to, so it takes another width to see padding.
TEST_CASE("the triangle is where it should be when the card pads its rows" *
          doctest::skip(!gpu())) {
    checkTriangle(50, 20, 25, 13);
}


// Each entry in a cache folder with the time it was written.
static std::map<std::wstring, disk::file_time_type> entries(const disk::path& folder) {
    std::map<std::wstring, disk::file_time_type> all;
    for (const auto& each : disk::directory_iterator(folder)) {
        all[each.path().filename().wstring()] = each.last_write_time();
    }

    return all;
}


TEST_CASE("a second start compiles nothing" * doctest::skip(!gpu())) {
    Quiet quiet;
    Temporary kept(L"orrery gpu second start");
    Cache cache(kept.path);

    REQUIRE(opened(testShaders(), cache).ok());
    auto before = entries(kept.path);
    CHECK_FALSE(before.empty());

    REQUIRE(opened(testShaders(), cache).ok());
    CHECK(entries(kept.path) == before);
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
TEST_CASE("with ORRERY_SHADERS unset, shaders beside the program are read" *
          doctest::skip(!gpu())) {
    char* self = nullptr;
    REQUIRE(_get_pgmptr(&self) == 0);

    checkMissing({}, disk::path(self).parent_path() / "shaders");
}
