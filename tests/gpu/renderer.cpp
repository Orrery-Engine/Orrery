#include "gpu.h"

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

    CHECK(chosen(cards, true) == 2);
}


TEST_CASE("the software card is chosen when nothing else will do") {
    std::vector<Gpu> cards{made(8, false), made(0, true, true)};

    CHECK(chosen(cards, true) == 1);
}


TEST_CASE("a real card is chosen ahead of a software one") {
    // The software one is given more memory, so that memory alone would pick it.
    std::vector<Gpu> cards{made(8, true, true), made(2, true)};

    CHECK(chosen(cards, true) == 1);
}


TEST_CASE("nothing is chosen when no card traces rays") {
    std::vector<Gpu> cards{made(8, false), made(0, false, true)};

    CHECK_FALSE(chosen(cards, true).has_value());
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
    if (pick) {
        choice = cards[*pick].name + ", as a real card comes ahead of software, then most memory";
    }

    std::string answer = gpu() ? "yes" : "no";
    MESSAGE("open would choose ", choice);
    // CI's summary reads this line, in .github/scripts/summary.ps1. A build that never prints
    // "gpu() says yes" fails, so change the two together.
    MESSAGE("gpu() says ", answer);
}


TEST_CASE("with no GPU that traces rays, opening says so" * doctest::skip(gpu())) {
    Quiet quiet;
    auto renderer = Renderer::open();

    REQUIRE_FALSE(renderer.ok());
    CHECK(renderer.error().code == "notFound");
    CHECK(renderer.error().path == "gpu");
}


TEST_CASE("opening and closing a renderer twenty times leaves no message "
          "from the debug layer" *
          doctest::skip(!gpu() || !listening())) {
    for (int round = 0; round < 20; round++) {
        CAPTURE(round);
        // Looked at after every close, so a failure says which round it was.
        Quiet quiet;
        auto renderer = Renderer::open();

        REQUIRE(renderer.ok());
        CHECK(renderer.value()->gpu().traces);

        // A capture each round, so that whatever one leaves behind is heard at the close.
        CHECK(renderer.value()->capture(16, 16).ok());
    }
}


// Every byte of a blank capture of this size.
static std::vector<uint8_t> blank(int width, int height) {
    std::vector<uint8_t> bytes;
    for (int pixel = 0; pixel < width * height; pixel++) {
        bytes.insert(bytes.end(), {13, 13, 15, 255});
    }

    return bytes;
}


// Takes a capture on a new renderer and checks its size and every byte.
static void checkBlank(int width, int height) {
    Quiet quiet;
    auto renderer = Renderer::open();
    REQUIRE(renderer.ok());

    auto picture = renderer.value()->capture(width, height);

    REQUIRE(picture.ok());
    CHECK(picture.value().width == width);
    CHECK(picture.value().height == height);
    CHECK(picture.value().pixels == blank(width, height));
}


// Asks for a size outside the range and checks what comes back.
static void checkRefused(int width, int height) {
    Quiet quiet;
    auto renderer = Renderer::open();
    REQUIRE(renderer.ok());

    auto picture = renderer.value()->capture(width, height);

    REQUIRE_FALSE(picture.ok());
    CHECK(picture.error().code == "range");
}


TEST_CASE("a blank capture is the size asked for "
          "and one colour" *
          doctest::skip(!gpu())) {
    checkBlank(64, 36);
}


// A row 64 pixels wide is exactly what Direct3D pads to, so it takes another width to see padding.
TEST_CASE("a capture whose rows are padded on the card "
          "is one colour too" *
          doctest::skip(!gpu())) {
    checkBlank(50, 20);
}


TEST_CASE("a capture 8 pixels wide is refused" * doctest::skip(!gpu())) { checkRefused(8, 36); }


TEST_CASE("a capture a pixel outside the range on any side is refused" * doctest::skip(!gpu())) {
    checkRefused(15, 16);
    checkRefused(16, 15);
    checkRefused(8193, 16);
    checkRefused(16, 8193);
}


TEST_CASE("a capture at the smallest and largest sides is taken" * doctest::skip(!gpu())) {
    checkBlank(16, 16);
    checkBlank(8192, 16);
    checkBlank(16, 8192);
}
