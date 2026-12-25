// Runs orrery-editor as somebody would, and reads the pictures it saves. The build puts it in
// build/dev.
#include "gpu.h"

#include "core/picture.h"
#include "core/platform.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <vector>

using namespace orrery;

namespace {

// Seconds that only a hang would reach.
constexpr double hang = 300;


// What the program printed, and what it exited with.
struct Ended {
    int code = 0;
    std::string printed;
};


Ended edit(const std::vector<std::string>& arguments) {
    auto file = repository() / "build/dev/orrery-editor.exe";
    auto program = platform::Program::start(file, arguments);
    REQUIRE(program.ok());

    Ended ended;
    while (auto line = program.value().line(hang)) {
        ended.printed += *line + "\n";
    }

    auto code = program.value().wait(hang);
    REQUIRE(code.has_value());
    ended.code = *code;
    return ended;
}


// The sheet at a size in pixels and a scale.
Picture sheet(const Temporary& folder, const std::string& size, const std::string& scale) {
    auto file = folder.path / (scale + ".png");
    auto shot = platform::spell(file);
    auto ended = edit({"--sheet", "--size", size, "--scale", scale, "--shot", shot});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    auto bytes = slurp(file);
    std::span encoded(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
    auto picture = platform::decode(encoded);
    REQUIRE(picture.ok());
    return picture.value();
}


struct Extent {
    int left = 0, top = 0, right = 0, bottom = 0;
};


// The box round whatever is written inside this one, whose own top left pixel has nothing on it.
Extent written(const Picture& picture, const Extent& area) {
    // Steps of a channel that a pixel at the edge of a letter differs by, at the least.
    constexpr int visible = 40;

    auto ground = colour(picture, area.left, area.top);
    Extent found{area.right, area.bottom, area.left, area.top};

    for (int y = area.top; y < area.bottom; y++) {
        for (int x = area.left; x < area.right; x++) {
            if (std::abs(colour(picture, x, y)[0] - ground[0]) < visible) {
                continue;
            }
            found.left = std::min(found.left, x);
            found.top = std::min(found.top, y);
            found.right = std::max(found.right, x + 1);
            found.bottom = std::max(found.bottom, y + 1);
        }
    }

    return found;
}

} // namespace


TEST_CASE("a window at 150% draws its letters at 150%" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery toolkit"};
    std::filesystem::create_directories(folder.path);

    // Where the inspector's Lamp is, and the same place at 150%.
    Extent small = written(sheet(folder, "1920x1080", "1"), {1630, 64, 1690, 94});
    Extent large = written(sheet(folder, "2880x1620", "1.5"), {2445, 96, 2535, 141});

    double wide = small.right - small.left;
    double tall = small.bottom - small.top;
    REQUIRE(wide > 30);
    REQUIRE(tall > 10);

    // Each edge can fall a pixel either way.
    CHECK(large.right - large.left == doctest::Approx(wide * 1.5).epsilon(2 / (wide * 1.5)));
    CHECK(large.bottom - large.top == doctest::Approx(tall * 1.5).epsilon(2 / (tall * 1.5)));
    CHECK(std::abs(large.left - small.left * 1.5) <= 2);
}


// Needs no card, as the flags are read before one is opened.
TEST_CASE("a flag the editor doesn't know stops it and is named") {
    auto ended = edit({"--sheet", "--colour"});

    CHECK(ended.code == 1);
    CHECK(ended.printed.find("nothing called --colour") != std::string::npos);
}
