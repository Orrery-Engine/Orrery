// The sample's command box: its glass over the room's picture, the keys that open and shut it, and
// where it stays when the window scrolls.
#include "editor.h"

#include <algorithm>
#include <cstddef>

using namespace orrery;

namespace {

// A part of the glass with nothing written on it, in a sheet of 1920 by 1080.
struct Bare {
    int left = 820, top = 460, right = 1200, bottom = 630;
};


// The name of the box's first offer, in a window of 1280 by 650.
struct Offer {
    int left = 395, top = 165, right = 500, bottom = 200;
};


// Which pixels of the first offer have something written on them. The glass under them is darker.
std::vector<bool> written(const Picture& picture) {
    // The least of a pixel's three colours, where the letters are almost white.
    constexpr int white = 150;

    Offer offer;
    std::vector<bool> marks;

    for (int y = offer.top; y < offer.bottom; y++) {
        for (int x = offer.left; x < offer.right; x++) {
            marks.push_back(std::ranges::min(colour(picture, x, y)) > white);
        }
    }

    return marks;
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
    auto early = played(folder, "key Space\nkey Ctrl+K\nwait 1000\n");
    auto late = played(folder, "key Space\nkey Ctrl+K\nwait 1200\n");
    CHECK(changed(early, late) > 1000);

    auto still = played(folder, "key Ctrl+K\nwait 1000\n");
    auto later = played(folder, "key Ctrl+K\nwait 1200\n");
    CHECK(changed(still, later) == 0);
}


TEST_CASE("Esc shuts the command box, and a second Esc leaves it shut" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery glass"};
    auto open = played(folder, "key Ctrl+K\n");
    auto shut = played(folder, "key Ctrl+K\nkey Escape\n");
    auto still = played(folder, "key Ctrl+K\nkey Escape\nkey Escape\n");

    CHECK(changed(open, shut) > 1000);
    CHECK(changed(shut, still) == 0);
}


TEST_CASE("Ctrl+K opens the command box, shuts it and opens it again" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery glass"};
    auto first = played(folder, "wait 100\n");
    auto open = played(folder, "key Ctrl+K\n");
    auto shut = played(folder, "key Ctrl+K\nkey Ctrl+K\n");
    auto again = played(folder, "key Ctrl+K\nkey Ctrl+K\nkey Ctrl+K\n");

    CHECK(changed(first, open) > 1000);
    CHECK(changed(first, shut) == 0);
    CHECK(changed(open, again) == 0);
}


TEST_CASE("the command box stays where it is when the window scrolls" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery glass"};
    auto before = written(played(folder, "key Ctrl+K\npoint 640 300\n", "1280x650"));
    auto after = written(played(folder, "key Ctrl+K\npoint 640 300\nwheel -5\n", "1280x650"));

    auto letters = std::ranges::count(before, true);
    REQUIRE(letters > 50);

    // What's behind the glass has moved, and that changes the faintest edge of a letter.
    int moved = 0;
    for (size_t index = 0; index < before.size(); index++) {
        if (before[index] != after[index]) {
            moved++;
        }
    }
    CHECK(moved < letters / 5);
}
