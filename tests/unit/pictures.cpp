// How a model's pictures are decoded, made to fit and refused.
#include "asset/pictures.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

namespace platform = orrery::platform;
namespace pictures = orrery::pictures;
using orrery::Picture;


// A black, solid picture of this size for a test to draw on.
static Picture blank(int width, int height) {
    Picture picture{width, height, std::vector<uint8_t>(size_t(width) * height * 4, 0)};
    for (size_t at = 3; at < picture.pixels.size(); at += 4) {
        picture.pixels[at] = 255;
    }

    return picture;
}


static uint8_t* pixel(Picture& picture, int x, int y) {
    size_t at = (size_t(y) * picture.width + x) * 4;
    return &picture.pixels[at];
}


static std::vector<uint8_t> png(const Picture& picture) {
    auto file = platform::encode(picture);
    REQUIRE(file.ok());

    return file.value();
}


// What one picture comes to, with all the room it needs.
static Picture fitted(const Picture& source) {
    auto file = png(source);
    pictures::File one{file, "one.png"};
    auto made = pictures::decode({&one, 1}, 1ull << 30, {});
    REQUIRE(made.ok());
    REQUIRE(made.value().size() == 1);

    return made.value()[0];
}


static void checkSame(const Picture& made, const Picture& expected) {
    REQUIRE(made.width == expected.width);
    REQUIRE(made.height == expected.height);

    // Not CHECK on the lists, which would print millions of numbers.
    bool same = made.pixels == expected.pixels;
    CHECK(same);
}


TEST_CASE("a picture 8192 wide is halved both ways, a block of four to a pixel") {
    Picture source = blank(8192, 16);
    Picture expected = blank(4096, 8);

    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 8192; x++) {
            uint8_t* at = pixel(source, x, y);
            at[0] = uint8_t((x / 2) % 251);
            at[1] = uint8_t((x % 2) * 10 + (y % 2) * 20);
            at[2] = uint8_t(y / 2);
        }
    }

    for (int y = 0; y < 8; y++) {
        for (int x = 0; x < 4096; x++) {
            uint8_t* at = pixel(expected, x, y);
            at[0] = uint8_t(x % 251);
            at[1] = 15;
            at[2] = uint8_t(y);
        }
    }

    checkSame(fitted(source), expected);
}


TEST_CASE("halving rounds each channel to the nearest whole number") {
    Picture source = blank(8192, 2);

    // The first block's four pixels. Their means are 0.5, 0.25, 0.75 and 254.25.
    uint8_t block[4][4]{{0, 0, 1, 255}, {0, 0, 1, 254}, {0, 0, 1, 254}, {2, 1, 0, 254}};
    for (int each = 0; each < 4; each++) {
        std::copy_n(block[each], 4, pixel(source, each % 2, each / 2));
    }

    Picture made = fitted(source);

    CHECK(made.pixels[0] == 1);
    CHECK(made.pixels[1] == 0);
    CHECK(made.pixels[2] == 1);
    CHECK(made.pixels[3] == 254);
}


TEST_CASE("an odd last row and column are dropped") {
    Picture source = blank(4097, 3);
    for (int x = 0; x < 4097; x++) {
        pixel(source, x, 2)[0] = 200;
    }

    for (int y = 0; y < 3; y++) {
        pixel(source, 4096, y)[1] = 200;
    }

    checkSame(fitted(source), blank(2048, 1));
}


TEST_CASE("a side of 1 stays 1 and its row is used twice") {
    for (bool tall : {false, true}) {
        CAPTURE(tall);
        Picture source = tall ? blank(1, 8192) : blank(8192, 1);
        Picture expected = tall ? blank(1, 4096) : blank(4096, 1);

        for (size_t at = 0; at < 8192; at++) {
            source.pixels[at * 4] = uint8_t((at / 2) % 200 + (at % 2) * 4);
        }

        for (size_t at = 0; at < 4096; at++) {
            expected.pixels[at * 4] = uint8_t(at % 200 + 2);
        }

        checkSame(fitted(source), expected);
    }
}


TEST_CASE("a picture is halved as many times as it takes, and one of 4096 not at all") {
    Picture made = fitted(blank(16384, 1));
    CHECK(made.width == 4096);
    CHECK(made.height == 1);

    Picture kept = blank(4096, 2);
    pixel(kept, 4095, 1)[0] = 9;
    checkSame(fitted(kept), kept);
}


TEST_CASE("pictures a byte over what's allowed are refused, and ones that just fit aren't") {
    auto small = png(blank(4, 4));
    auto wide = png(blank(8192, 2));
    pictures::File files[]{{small, "small.png"}, {wide, "wide.png"}};

    // Counted as they end up: 4 by 4 and 4096 by 1.
    uint64_t needed = 2 * sizeof(Picture) + 4 * 4 * 4 + 4096 * 4;

    auto fits = pictures::decode(files, needed, {});
    REQUIRE(fits.ok());
    CHECK(fits.value().size() == 2);

    auto over = pictures::decode(files, needed - 1, {});
    REQUIRE_FALSE(over.ok());
    CHECK(over.error().code == "range");
}


TEST_CASE("of two bad pictures the first in the list is named") {
    auto good = png(blank(4, 4));
    auto cut = good;
    cut.resize(cut.size() - 8); // its sides are still there to be read
    std::vector<uint8_t> words{'n', 'o'};

    // One that fails on being measured and one that only fails on being decoded, in both orders.
    for (auto [first, second] : {std::pair{cut, words}, {words, cut}, {cut, cut}}) {
        pictures::File files[]{{good, "good.png"}, {first, "first.png"}, {second, "second.png"}};

        auto made = pictures::decode(files, 1ull << 30, {});
        REQUIRE_FALSE(made.ok());
        CHECK(made.error().code == "invalid");
        CHECK(made.error().detail.find("first.png") != std::string::npos);
        CHECK(made.error().detail.find("second.png") == std::string::npos);
    }
}


TEST_CASE("a picture with a side over the limit stays out of range and is named") {
    // A PNG 16,385 pixels wide and 1 high, as far as the end of its header, which is all that
    // measuring it reads before refusing.
    std::vector<uint8_t> wide{
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, //
        0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x40, 0x01, 0x00, 0x00, 0x00, 0x01, //
        0x01, 0x00, 0x00, 0x00, 0x00, 0xe1, 0x26, 0xe0, 0xcb, 0x00, 0x00, 0x00, //
        0x17, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x63, 0x60, 0x18, 0x05, 0xa3, //
        0x60, 0x14, 0x8c, 0x82, 0x51, 0x30, 0x0a, 0x46, 0xc1, 0xc8, 0x03, 0x00, //
        0x08, 0x02, 0x00, 0x01, 0xb2, 0x1e, 0x3b, 0x6d, 0x00, 0x00, 0x00, 0x00, //
        0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
    };
    pictures::File one{wide, "wide.png"};

    auto made = pictures::decode({&one, 1}, 1ull << 30, {});
    REQUIRE_FALSE(made.ok());
    CHECK(made.error().code == "range");
    CHECK(made.error().detail.find("wide.png") != std::string::npos);
}


TEST_CASE("a name too long to pass on is left out of a refusal") {
    std::vector<uint8_t> words{'n', 'o'};

    for (size_t length : {1024, 1025}) {
        CAPTURE(length);
        pictures::File one{words, std::string(length, 'a')};

        auto made = pictures::decode({&one, 1}, 1ull << 30, {});
        REQUIRE_FALSE(made.ok());
        bool named = made.error().detail.find(one.name) != std::string::npos;
        CHECK(named == (length == 1024));
    }
}


TEST_CASE("pictures asked for after a stop aren't looked at") {
    std::vector<uint8_t> words{'n', 'o'};
    pictures::File one{words, "one.png"};
    std::stop_source source;
    source.request_stop();

    auto made = pictures::decode({&one, 1}, 1ull << 30, source.get_token());
    REQUIRE_FALSE(made.ok());
    CHECK(made.error().code == "busy");
}
