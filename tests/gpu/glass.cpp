// The sample's glass, with the room's picture still under it and then moving.
#include "editor.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using namespace orrery;

namespace {

// A part of the glass with nothing written on it, in a sheet of 1920 by 1080.
struct Bare {
    int left = 820, top = 460, right = 1200, bottom = 630;
};


// The sheet once a script has been played.
Picture played(const Temporary& folder, const std::string& script) {
    std::filesystem::create_directories(folder.path);
    auto steps = folder.path / "test.script";
    auto shot = folder.path / "test.png";
    std::ofstream(steps, std::ios::binary) << script;

    auto ended = edit({"--sheet", "--size", "1920x1080", "--script", platform::spell(steps),
                       "--shot", platform::spell(shot)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);
    return saved(shot);
}


// How many pixels of the bare part aren't the same in both, in any of their colours.
int changed(const Picture& one, const Picture& other) {
    Bare bare;
    int count = 0;

    for (int y = bare.top; y < bare.bottom; y++) {
        for (int x = bare.left; x < bare.right; x++) {
            if (colour(one, x, y) != colour(other, x, y)) {
                count++;
            }
        }
    }

    return count;
}

} // namespace


TEST_CASE("the glass follows what moves under it" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery glass"};

    // The wait is the script's own time, so two runs of one script are drawn alike.
    auto early = played(folder, "key Space\nwait 1000\n");
    auto late = played(folder, "key Space\nwait 1200\n");
    CHECK(changed(early, late) > 1000);

    auto still = played(folder, "wait 1000\n");
    auto later = played(folder, "wait 1200\n");
    CHECK(changed(still, later) == 0);
}
