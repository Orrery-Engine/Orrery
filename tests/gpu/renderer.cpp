#include "gpu.h"
#include <doctest/doctest.h>

#include <cmath>
#include <string>
#include <vector>

using namespace orrery;
using namespace orrery::render;


// A made-up card. choose reads nothing of it but these.
static Gpu made(uint64_t memory, bool traces, bool software = false) {
    Gpu card{"", memory, traces, software};
    return card;
}


// software is true in all of these, so that ORRERY_SOFTWARE=1 changes nothing.
TEST_CASE("the card with the most memory that traces rays is chosen") {
    std::vector<Gpu> cards{made(2, true), made(16, false), made(8, true), made(4, true)};

    CHECK(chosen(cards, true).value() == 2);
}


TEST_CASE("the software card is chosen when nothing else will do") {
    std::vector<Gpu> cards{made(8, false), made(0, true, true)};

    CHECK(chosen(cards, true).value() == 1);
}


TEST_CASE("a real card is chosen ahead of a software one") {
    // The software one is given more memory, so that memory alone would pick it.
    std::vector<Gpu> cards{made(8, true, true), made(2, true)};

    CHECK(chosen(cards, true).value() == 1);
}


TEST_CASE("nothing is chosen when no card traces rays") {
    std::vector<Gpu> cards{made(8, false), made(0, false, true)};

    auto refusal = chosen(cards, true);

    REQUIRE_FALSE(refusal.ok());
    CHECK(refusal.error().code == "notFound");
    CHECK(refusal.error().path == "gpu");
    CHECK(refusal.error().detail.find("RTX 20-series") != std::string::npos);
}


TEST_CASE("the cards are asked best first and no further than the first that traces rays") {
    std::vector<Gpu> cards{made(2, true), made(16, false), made(8, true), made(4, true)};
    std::vector<size_t> asked;

    direct3d::choose(cards, true, [&](size_t index) {
        asked.push_back(index);
        return cards[index].traces;
    });

    CHECK(asked == std::vector<size_t>{1, 2});
}


TEST_CASE("every GPU here is listed with whether it traces rays") {
    Quiet quiet;
    auto cards = gpus();
    auto pick = chosen(cards, false);

    bool software = false;
    for (const auto& card : cards) {
        software = software || card.software;

        // doctest prints a char pointer as 1, so the words are strings.
        std::string rays = card.traces ? "traces rays" : "doesn't trace rays";
        std::string kind = card.software ? "software" : "hardware";
        MESSAGE(card.name, ", ", card.memory / (1024 * 1024), " MB of its own, ", rays, ", ", kind);
    }

    CHECK(software);

    std::string choice = "nothing, as no card here traces rays";
    if (pick.ok()) {
        auto why = ", as a real card comes ahead of software, then most memory";
        choice = cards[pick.value()].name + why;
    }

    std::string answer = gpu() ? "yes" : "no";
    MESSAGE("open would choose ", choice);
    // CI's summary reads this line, in .github/scripts/summary.ps1. A build that never prints
    // "gpu() says yes" fails, so change the two together.
    MESSAGE("gpu() says ", answer);
}


TEST_CASE("opening and closing a renderer twenty times leaves no message "
          "from the debug layer" *
          doctest::skip(!gpu() || !listening())) {
    Level level;
    level.box(level.red(), {{0, 0, -3}});

    for (int round = 0; round < 20; round++) {
        CAPTURE(round);
        // Looked at after every close, so a failure says which round it was.
        Quiet quiet;
        auto renderer = opened(level);

        REQUIRE(renderer.ok());
        CHECK(renderer.value()->gpu().traces);

        // A capture each round, so that whatever one leaves behind is heard at the close.
        renderer.value()->refresh(level.world);
        CHECK(renderer.value()->capture({}, 16, 16).ok());
    }
}


// Checks every pixel against a box a metre across whose front face is 2 m ahead of the camera. Only
// that face shows, as a square in the middle. A pixel's width along each edge is left to the card.
static void checkPixels(const Picture& picture) {
    const std::vector<int> red{255, 0, 0};
    const std::vector<int> blank{13, 13, 15};
    int reds = 0;
    int blanks = 0;
    std::vector<std::string> wrong;

    // The view is 60 degrees high, and pixels are square.
    double half = 0.5 / (2 * std::tan(30 * radiansPerDegree)) * picture.height / 2;

    for (int y = 0; y < picture.height; y++) {
        for (int x = 0; x < picture.width; x++) {
            std::vector<int> got = colour(picture, x, y);

            // How far the pixel's centre is inside the square's nearest edge.
            double across = std::abs(x + 0.5 - picture.width / 2.0);
            double down = std::abs(y + 0.5 - picture.height / 2.0);
            double inside = half - std::max(across, down);

            reds += got == red;
            blanks += got == blank;

            bool right = got == red || got == blank;
            if (inside >= 0.5) {
                right = got == red;
            }
            if (inside <= -0.5) {
                right = got == blank;
            }
            if (!right) {
                wrong.push_back(std::to_string(x) + "," + std::to_string(y));
            }
        }
    }

    CAPTURE(picture.width);
    CAPTURE(picture.height);
    CAPTURE((wrong.empty() ? "" : wrong.front()));
    CHECK(wrong.size() == 0);
    CHECK(reds > 0);
    CHECK(blanks > 0);
}


// Takes a capture on a new renderer and checks its size and every pixel.
static void checkCapture(int width, int height) {
    Quiet quiet;
    Level level;
    level.box(level.red(), {{0, 0, -2.5}});
    auto renderer = opened(level);
    REQUIRE(renderer.ok());
    renderer.value()->refresh(level.world);

    auto picture = renderer.value()->capture({}, width, height, Layer::colour);

    REQUIRE(picture.ok());
    CHECK(picture.value().width == width);
    CHECK(picture.value().height == height);
    REQUIRE(picture.value().pixels.size() == size_t(width) * height * 4);
    checkPixels(picture.value());
}


// Asks for a size outside the range and checks what comes back.
static void checkRefused(int width, int height) {
    Quiet quiet;
    Level level;
    auto renderer = opened(level);
    REQUIRE(renderer.ok());

    auto picture = renderer.value()->capture({}, width, height, Layer::colour);

    REQUIRE_FALSE(picture.ok());
    CHECK(picture.error().code == "range");
    CHECK(renderer.value()->eye(width, height) == nullptr);
}


TEST_CASE("a capture is the size asked for, "
          "red inside the box and blank outside" *
          doctest::skip(!gpu())) {
    checkCapture(64, 36);
}


// A row 64 pixels wide is exactly what Direct3D pads to, so it takes another width to see padding.
TEST_CASE("a capture whose rows are padded on the card "
          "is right in every pixel" *
          doctest::skip(!gpu())) {
    checkCapture(50, 20);
}


TEST_CASE("a capture 8 pixels wide is refused" * doctest::skip(!gpu())) { checkRefused(8, 36); }


TEST_CASE("a capture a pixel outside the range on any side is refused" * doctest::skip(!gpu())) {
    checkRefused(15, 16);
    checkRefused(16, 15);
    checkRefused(8193, 16);
    checkRefused(16, 8193);
}


TEST_CASE("a capture at the smallest and largest sides is taken" * doctest::skip(!gpu())) {
    checkCapture(16, 16);
    checkCapture(8192, 16);
    checkCapture(16, 8192);
}
