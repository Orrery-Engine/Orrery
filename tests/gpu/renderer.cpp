#include "gpu.h"

#include <string>

using namespace orrery;
using namespace orrery::render;


TEST_CASE("every GPU here is listed with whether it traces rays") {
    Quiet quiet;
    auto cards = gpus();
    auto chosen = direct3d::choose(cards, false);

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
    if (chosen) {
        choice = cards[*chosen].name + ", as a real card comes ahead of software, then most memory";
    }

    std::string answer = gpu() ? "yes" : "no";
    MESSAGE("open would choose ", choice);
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
          doctest::skip(!gpu())) {
    for (int round = 0; round < 20; round++) {
        CAPTURE(round);
        // Looked at after every close, so a failure says which round it was.
        Quiet quiet;
        auto renderer = Renderer::open();

        REQUIRE(renderer.ok());
        CHECK(renderer.value()->gpu().traces);
    }
}
