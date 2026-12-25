// The room's light on the panels beside it, in the sample's own frame.
#include "editor.h"

#include <array>
#include <vector>

using namespace orrery;

namespace {

// In a sheet of 1920 by 1080, a part of the left column's face, just inside the line along the edge
// that faces the room. The moon's window is beside the upper one and the candles are beside the lower.
struct Part {
    int left, top, right, bottom;
};

constexpr Part candles{255, 860, 261, 960};
constexpr Part moon{255, 60, 261, 90};

// The left column's face beside the candles in a window of 1280 by 650.
constexpr Part squat{255, 520, 261, 620};

// The same face further from the room than the light reaches, left of its icons.
constexpr Part margin{10, 520, 20, 620};

// The inspector's own edge, beside the darkest part of the room.
constexpr Part dark{1555, 230, 1561, 330};

// The same panel as the candles', further from the room than the light reaches, below its icons.
constexpr Part past{20, 860, 60, 960};


// The average red, green and blue in a part.
std::array<double, 3> mean(const Picture& picture, const Part& part) {
    std::array<double, 3> sum{};

    for (int y = part.top; y < part.bottom; y++) {
        for (int x = part.left; x < part.right; x++) {
            auto pixel = colour(picture, x, y);
            for (size_t channel = 0; channel < sum.size(); channel++) {
                sum[channel] += pixel[channel];
            }
        }
    }

    for (double& each : sum) {
        each /= double(part.right - part.left) * (part.bottom - part.top);
    }
    return sum;
}


// How many pixels of a part aren't the same in both.
int changed(const Picture& one, const Picture& other, const Part& part) {
    int count = 0;

    for (int y = part.top; y < part.bottom; y++) {
        for (int x = part.left; x < part.right; x++) {
            if (colour(one, x, y) != colour(other, x, y)) {
                count++;
            }
        }
    }

    return count;
}

} // namespace


TEST_CASE("a panel's edge is warmer and brighter beside the candles than beside the dark" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery light"};
    auto picture = played(folder, "wait 100\n");
    auto lit = mean(picture, candles);
    auto unlit = mean(picture, dark);

    // Steps of a channel. The command box dims both alike.
    CHECK(lit[0] > unlit[0] + 5);
    CHECK(lit[0] - lit[2] > unlit[0] - unlit[2] + 5);
}


TEST_CASE("a panel is lit beside the candles in a window 1280 by 650" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery light"};
    auto picture = played(folder, "key Ctrl+K\n", "1280x650");
    auto lit = mean(picture, squat);

    // A panel's plain face, so that what's lit is a panel and not the room itself.
    CHECK(mean(picture, margin) == std::array<double, 3>{24, 24, 26});

    // Steps of red over blue. The plain face has less red than blue.
    CHECK(lit[0] - lit[2] > 2);
}


TEST_CASE("a panel's edge is bluer beside the moonlit window than beside the candles" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery light"};
    auto picture = played(folder, "wait 100\n");
    auto moonlit = mean(picture, moon);
    auto lit = mean(picture, candles);

    CHECK(moonlit[2] - moonlit[0] > lit[2] - lit[0] + 5);
}


TEST_CASE("a panel's edge follows the picture beside it" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery light"};

    // Seconds of the script's own time, so two runs of one script are drawn alike.
    auto early = played(folder, "key Space\nwait 1000\n");
    auto late = played(folder, "key Space\nwait 3000\n");
    CHECK(changed(early, late, candles) > 100);

    auto still = played(folder, "wait 1000\n");
    auto later = played(folder, "wait 3000\n");
    CHECK(changed(still, later, candles) == 0);
}


TEST_CASE("a panel's face is its plain colour past the light's reach" * doctest::skip(!gpu())) {
    Temporary folder{L"orrery light"};
    auto picture = played(folder, "wait 100\n");

    // #212123 under the 26% of black that the command box dims everything with.
    auto plain = std::vector<int>{24, 24, 26};
    for (int y = past.top; y < past.bottom; y++) {
        for (int x = past.left; x < past.right; x++) {
            REQUIRE(colour(picture, x, y) == plain);
        }
    }
}
