#include "core/picture.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace platform = orrery::platform;
using orrery::Picture;
using Bytes = std::vector<uint8_t>;


// An 8 by 8 grey JPEG, made by hand.
static Bytes jpeg() {
    Bytes file{0xff, 0xd8, 0xff, 0xdb, 0x00, 0x43, 0x00};
    file.insert(file.end(), 64, uint8_t(1));

    Bytes rest{
        0xff, 0xc0, 0x00, 0x0b, 0x08, 0x00, 0x08, 0x00, 0x08, 0x01, 0x01, 0x11, 0x00, // its size
        0xff, 0xc4, 0x00, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,             // a code table
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,             //
        0xff, 0xc4, 0x00, 0x14, 0x10, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,             // another
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,             //
        0xff, 0xda, 0x00, 0x08, 0x01, 0x01, 0x00, 0x00, 0x3f, 0x00, 0x3f,             // the scan
        0xff, 0xd9,                                                                   // the end
    };
    file.insert(file.end(), rest.begin(), rest.end());

    return file;
}


// A PNG 16,385 pixels wide and 1 high, one over the limit, made by hand.
static Bytes widePng() {
    return {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x40, 0x01,
        0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0xe1, 0x26, 0xe0, 0xcb, 0x00, 0x00, 0x00, 0x17, 0x49, 0x44, 0x41,
        0x54, 0x78, 0xda, 0x63, 0x60, 0x18, 0x05, 0xa3, 0x60, 0x14, 0x8c, 0x82, 0x51, 0x30, 0x0a, 0x46, 0xc1, 0xc8, 0x03, 0x00,
        0x08, 0x02, 0x00, 0x01, 0xb2, 0x1e, 0x3b, 0x6d, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
    };
}


// A 4 by 3 PNG written by Microsoft Edge 159, from a canvas's toDataURL('image/png'), so that
// one honest file comes from a writer that isn't ours.
static Bytes edgePng() {
    return {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x04,
        0x00, 0x00, 0x00, 0x03, 0x08, 0x06, 0x00, 0x00, 0x00, 0xb4, 0xf4, 0xae, 0xc6, 0x00, 0x00, 0x00, 0x3f, 0x49, 0x44, 0x41,
        0x54, 0x78, 0x01, 0x00, 0x33, 0x00, 0xcc, 0xff, 0x02, 0xff, 0x00, 0x00, 0xff, 0x00, 0xff, 0x00, 0xff, 0x00, 0x00, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0x02, 0x01, 0x00, 0x00, 0x00, 0x0a, 0x15, 0x1e, 0x00, 0xc8, 0x64, 0x33, 0x00, 0x81, 0x81,
        0x81, 0x00, 0x02, 0x01, 0x02, 0x03, 0x00, 0xf0, 0xe7, 0xde, 0x00, 0x92, 0x50, 0xfb, 0x00, 0x91, 0x80, 0x7f, 0x00, 0x00,
        0x00, 0x00, 0xff, 0xff, 0xf7, 0xa1, 0x57, 0x9b, 0x00, 0x00, 0x00, 0x06, 0x49, 0x44, 0x41, 0x54, 0x03, 0x00, 0x0f, 0x8a,
        0x13, 0x45, 0x65, 0xfa, 0x11, 0xe3, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
    };
}


// A good BMP of one blue pixel, 24 bits.
static Bytes bmp() {
    return {
        'B', 'M', 58, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,                                // the file's header
        40,  0,   0,  0, 1, 0, 0, 0, 1, 0, 0,  0, 1, 0, 24, 0,                         // the picture's
        0,   0,   0,  0, 4, 0, 0, 0, 0, 0, 0,  0, 0, 0, 0,  0, 0, 0, 0, 0, 0, 0, 0, 0, //
        255, 0,   0,  0,                                                               // the pixel
    };
}


// Edge's PNG with one more chunk after its IHDR, which ends 33 bytes in.
static Bytes edgeWith(const Bytes& chunk) {
    Bytes file = edgePng();
    file.insert(file.begin() + 33, chunk.begin(), chunk.end());

    return file;
}


// A 2 by 1 PNG made by hand, a red pixel and a green one from a palette, with a tRNS chunk that
// makes the red one see-through.
static Bytes seeThroughPng() {
    return {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02,
        0x00, 0x00, 0x00, 0x01, 0x08, 0x03, 0x00, 0x00, 0x00, 0xc3, 0xfc, 0x8f, 0xb8, 0x00, 0x00, 0x00, 0x06, 0x50, 0x4c, 0x54,
        0x45, 0xff, 0x00, 0x00, 0x00, 0xff, 0x00, 0xd2, 0x87, 0xef, 0x71, 0x00, 0x00, 0x00, 0x01, 0x74, 0x52, 0x4e, 0x53, 0x00,
        0x40, 0xe6, 0xd8, 0x66, 0x00, 0x00, 0x00, 0x0b, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x60, 0x60, 0x04, 0x00, 0x00,
        0x04, 0x00, 0x02, 0xbf, 0x7a, 0x3f, 0x4a, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
    };
}


// Where the name of the first chunk so named starts, at this byte or later.
static size_t named(const Bytes& file, std::string_view name, size_t from = 0) {
    size_t at = std::search(file.begin() + from, file.end(), name.begin(), name.end()) - file.begin();
    REQUIRE(at < file.size());

    return at;
}


// The length a chunk gives in the four bytes before its name.
static size_t lengthBefore(const Bytes& file, size_t name) {
    return size_t(file[name - 4]) << 24 | size_t(file[name - 3]) << 16 | size_t(file[name - 2]) << 8 | file[name - 1];
}


// A picture of one grey all over, opaque.
static Picture flat(int width, int height, uint8_t grey) {
    Picture picture{width, height, Bytes(size_t(width) * height * 4, grey)};

    for (size_t alpha = 3; alpha < picture.pixels.size(); alpha += 4) {
        picture.pixels[alpha] = 255;
    }

    return picture;
}


// A picture of noise, the same every time, which compresses to plenty of data.
static Picture noisy(int width, int height) {
    Picture picture = flat(width, height, 0);
    uint32_t noise = 1;

    for (auto& channel : picture.pixels) {
        noise = noise * 1103515245 + 12345;
        channel = uint8_t(noise >> 16);
    }

    return picture;
}


static Bytes written(const Picture& picture) {
    auto file = platform::encode(picture);
    REQUIRE(file.ok());

    return file.value();
}


// The pixels of a file that has to read.
static Bytes pixelsOf(const Bytes& file) {
    auto picture = platform::decode(file);
    REQUIRE(picture.ok());

    return picture.value().pixels;
}


// The code decode refuses these bytes with, or nothing when it reads them.
static std::string refusal(std::span<const uint8_t> file) {
    auto picture = platform::decode(file);

    return picture.ok() ? "" : picture.error().code;
}


// Every start of the file that stops short of its end, from no bytes to all but one.
static void refusedAtEveryCut(const Bytes& file) {
    for (size_t length = 0; length < file.size(); length++) {
        CAPTURE(length);
        CHECK(refusal({file.data(), length}) == "invalid");
    }
}


TEST_CASE("a picture written as PNG reads back pixel for pixel") {
    // Alpha 0 and 1 with colour under them are what a format that multiplies colour by alpha loses.
    Bytes pixels{
        10,  20, 30, 255, 40, 50,  60, 0,   70, 80, 90,  1, // the top row
        255, 0,  0,  128, 0,  255, 0,  254, 0,  0,  255, 7, // the bottom row
    };
    Picture picture{3, 2, pixels};

    auto back = platform::decode(written(picture));

    REQUIRE(back.ok());
    CHECK(back.value().width == 3);
    CHECK(back.value().height == 2);
    CHECK(back.value().pixels == picture.pixels);
}


TEST_CASE("one picture written twice gives the same bytes") {
    // Noise, so that there's plenty of compressed data for two writes to disagree about.
    Picture picture = noisy(256, 256);

    Bytes first = written(picture);
    written(flat(64, 64, 200));

    CHECK(written(picture) == first);
}


TEST_CASE("a PNG cut short is refused") {
    Bytes file = written(flat(16, 16, 100));

    CHECK(refusal({file.data(), file.size() / 2}) == "invalid");
    refusedAtEveryCut(file);
}


// What a person reads when a PNG's checksums don't match.
static const std::string damaged = "This PNG is damaged. Copy the file again from where it came, or save it again.";


static void refusedAsDamaged(const Bytes& file) {
    auto picture = platform::decode(file);

    REQUIRE_FALSE(picture.ok());
    CHECK(picture.error().code == "invalid");
    CHECK(picture.error().detail == damaged);
}


TEST_CASE("a PNG with a bit flipped in its picture data is refused as damaged") {
    Bytes file = written(noisy(64, 64));

    size_t name = named(file, "IDAT");
    file[name + 4 + lengthBefore(file, name) / 2] ^= 1;

    refusedAsDamaged(file);
}


TEST_CASE("a PNG whose IDAT has turned into iDAT is refused as damaged") {
    // Large enough to be cut into several, so that Windows has others to read without this one.
    Bytes file = written(noisy(512, 512));
    size_t second = named(file, "IDAT", named(file, "IDAT") + 4);

    file[second] ^= 0x20; // the bit that says a chunk can be skipped

    refusedAsDamaged(file);
}


TEST_CASE("a bit flipped in a PNG's transparency gets it refused as damaged") {
    Bytes file = seeThroughPng();
    CHECK(pixelsOf(file) == Bytes{255, 0, 0, 0, 0, 255, 0, 255});

    file[named(file, "tRNS") + 4] ^= 1;

    refusedAsDamaged(file);
}


TEST_CASE("a bit flipped in a PNG's comment leaves it reading the same") {
    // A tEXt chunk saying "Comment: honest", with its right checksum.
    Bytes file = edgeWith({
        0x00, 0x00, 0x00, 0x0e, 't', 'E', 'X', 't', 'C', 'o',  'm',  'm',  'e',
        'n',  't',  0x00, 'h',  'o', 'n', 'e', 's', 't', 0xb0, 0x90, 0xf7, 0x2f,
    });

    file[named(file, "honest")] ^= 1;

    CHECK(pixelsOf(file) == pixelsOf(edgePng()));
}


TEST_CASE("a PNG with a wrong sum on its colour profile reads") {
    // An iCCP chunk holding a profile that swaps red and green, its sum's last bit flipped.
    Bytes file = edgeWith({
        0x00, 0x00, 0x00, 0xe7, 0x69, 0x43, 0x43, 0x50, 0x70, 0x72, 0x6f, 0x62, 0x65, 0x00, 0x00, 0x78, 0x9c, 0x63, 0x60, 0x60, 0x7c,
        0xc1, 0xc0, 0xc0, 0xc0, 0xc0, 0x24, 0xc0, 0xc0, 0x90, 0x9b, 0x57, 0x52, 0x14, 0xe4, 0xee, 0xa4, 0x10, 0x11, 0x19, 0xa5, 0xc0,
        0xfe, 0x8a, 0x81, 0x87, 0x41, 0x92, 0x01, 0x0c, 0x12, 0x93, 0x8b, 0x0b, 0x18, 0xf0, 0x82, 0x6f, 0xd7, 0x18, 0x18, 0x41, 0xf4,
        0x65, 0x5d, 0xfc, 0xea, 0xb0, 0x02, 0xce, 0x94, 0xd4, 0xe2, 0x64, 0x06, 0x06, 0x86, 0x0f, 0x0c, 0x0c, 0x0c, 0xe9, 0xc9, 0x05,
        0x45, 0x25, 0x0c, 0x0c, 0x8c, 0x11, 0x0c, 0x0c, 0x0c, 0xbc, 0xe5, 0x25, 0x05, 0x20, 0x76, 0x06, 0x03, 0x03, 0x83, 0x48, 0x51,
        0x44, 0x64, 0x14, 0x03, 0x03, 0x63, 0x0d, 0x88, 0x9d, 0x0e, 0x61, 0x4f, 0x00, 0xb1, 0x93, 0x20, 0xec, 0x25, 0x60, 0x35, 0x21,
        0x41, 0xce, 0x0c, 0x0c, 0x8c, 0x3b, 0x18, 0x18, 0x18, 0xf8, 0xd2, 0x21, 0xec, 0x13, 0x20, 0x76, 0x12, 0x84, 0x7d, 0x03, 0xc4,
        0x86, 0xda, 0x05, 0x02, 0xbc, 0xfe, 0x45, 0x45, 0xa9, 0x45, 0x95, 0x0a, 0x05, 0x45, 0xf9, 0x49, 0xa9, 0x64, 0xb8, 0x1b, 0x2f,
        0x28, 0x49, 0xad, 0x28, 0x01, 0xd1, 0x79, 0xf9, 0x79, 0x60, 0xb3, 0x41, 0x61, 0x0a, 0x91, 0x41, 0x84, 0x15, 0x42, 0x2c, 0x69,
        0x1a, 0x03, 0xc3, 0xf6, 0x76, 0x06, 0x06, 0x89, 0x3b, 0x08, 0xb1, 0xfc, 0x25, 0x0c, 0x0c, 0x16, 0xdf, 0x18, 0x18, 0x98, 0xfb,
        0x11, 0x62, 0x2a, 0x8b, 0x18, 0x18, 0xf8, 0x9b, 0x19, 0x18, 0xb6, 0x1d, 0x4a, 0x2e, 0x2d, 0x2a, 0x83, 0x5a, 0xc5, 0x08, 0x32,
        0x8e, 0x10, 0x1f, 0x00, 0x92, 0x2b, 0x3e, 0x05, 0x62, 0xd5, 0x28, 0x81,
    });

    CHECK(pixelsOf(file) == pixelsOf(edgePng()));
}


TEST_CASE("a gamma of 1.0 in a PNG leaves its pixels as they were") {
    // Only a wrong sum on a chunk that changes no pixel is safe to let through.
    Bytes gamma{0x00, 0x00, 0x00, 0x04, 'g', 'A', 'M', 'A', 0x00, 0x01, 0x86, 0xa0, 0x31, 0xe8, 0x96, 0x5f};

    CHECK(pixelsOf(edgeWith(gamma)) == pixelsOf(edgePng()));
}


// The bytes of a PNG's signature, and of each chunk with a capital name or the name tRNS.
static std::vector<size_t> makingThePicture(const Bytes& file) {
    std::vector<size_t> places{0, 1, 2, 3, 4, 5, 6, 7};

    for (size_t start = 8; start < file.size();) {
        size_t end = start + 12 + lengthBefore(file, start + 4);
        std::string name(file.begin() + start + 4, file.begin() + start + 8);

        for (size_t place = start; place < end && (std::isupper(name[0]) || name == "tRNS"); place++) {
            places.push_back(place);
        }

        start = end;
    }

    return places;
}


// Chunks a reader may skip, other than tRNS, aren't flipped here.
TEST_CASE("any one bit flipped in what makes the picture gets a PNG refused") {
    for (Bytes file : {edgePng(), written(flat(4, 4, 100)), seeThroughPng()}) {
        for (size_t place : makingThePicture(file)) {
            for (int bit = 0; bit < 8; bit++) {
                CAPTURE(place);
                CAPTURE(bit);
                file[place] ^= uint8_t(1 << bit);
                CHECK(refusal(file) == "invalid");
                file[place] ^= uint8_t(1 << bit);
            }
        }
    }
}


TEST_CASE("a PNG written by another program reads with the pixels it was made with") {
    Bytes pixels{
        255, 0, 0, 255, 0,   255, 0,   255, 0,   0,   255, 255, 255, 255, 255, 255, // the top row
        0,   0, 0, 255, 10,  20,  30,  255, 200, 100, 50,  255, 128, 128, 128, 255, // the middle one
        1,   2, 3, 255, 250, 251, 252, 255, 90,  180, 45,  255, 17,  0,   255, 255, // the bottom one
    };

    auto picture = platform::decode(edgePng());

    REQUIRE(picture.ok());
    CHECK(picture.value().width == 4);
    CHECK(picture.value().height == 3);
    CHECK(picture.value().pixels == pixels);
}


TEST_CASE("a JPEG cut short is refused wherever the cut falls") { refusedAtEveryCut(jpeg()); }


TEST_CASE("a cut JPEG isn't passed by the end of its thumbnail") {
    Bytes file = jpeg();
    Bytes thumbnail{0xff, 0xe1, 0x00, 0x06, 0xff, 0xd8, 0xff, 0xd9};
    file.insert(file.begin() + 2, thumbnail.begin(), thumbnail.end());

    CHECK(refusal(file) == "");

    file.resize(file.size() - 2);
    CHECK(refusal(file) == "invalid");
}


TEST_CASE("a JPEG with several scans is whole only at its end") {
    // Two stretches of picture data holding a stuffed FF, a restart marker and padding.
    Bytes file{
        0xff, 0xd8,                                                       // the start
        0xff, 0xda, 0x00, 0x02, 0x11, 0xff, 0x00, 0xd9, 0xff, 0xd0, 0x22, // a scan
        0xff, 0xff, 0xc4, 0x00, 0x02,                                     // a table
        0xff, 0xda, 0x00, 0x02, 0x33,                                     // another scan
        0xff, 0xff, 0xd9,                                                 // the end
    };

    for (size_t length = 0; length < file.size(); length++) {
        CAPTURE(length);
        CHECK_FALSE(orrery::whole({file.data(), length}).ok());
    }
    CHECK(orrery::whole(file).ok());
}


TEST_CASE("a JPEG segment too short to count its own length is refused") {
    CHECK_FALSE(orrery::whole(Bytes{0xff, 0xd8, 0xff, 0xe0, 0x00, 0x01, 0xff, 0xd9}).ok());
}


TEST_CASE("bytes left over after the end of a picture are fine") {
    for (Bytes file : {written(flat(2, 2, 9)), jpeg()}) {
        file.insert(file.end(), {1, 2, 3});

        CHECK(refusal(file) == "");
    }
}


TEST_CASE("bytes that are no picture are refused") {
    std::string text = "{ not a picture";

    CHECK(refusal(Bytes(text.begin(), text.end())) == "invalid");
}


TEST_CASE("a BMP is refused") { CHECK(refusal(bmp()) == "invalid"); }


TEST_CASE("a BMP isn't measured, though Windows could read it") {
    auto sides = platform::measure(bmp());
    REQUIRE_FALSE(sides.ok());
    CHECK(sides.error().code == "invalid");
    CHECK(sides.error().detail.find("PNG or JPEG") != std::string::npos);
}


TEST_CASE("a JPEG reads at its own size") {
    auto picture = platform::decode(jpeg());

    REQUIRE(picture.ok());
    CHECK(picture.value().width == 8);
    CHECK(picture.value().height == 8);
    REQUIRE(picture.value().pixels.size() == 8 * 8 * 4);

    for (size_t index = 0; index < picture.value().pixels.size(); index++) {
        int channel = picture.value().pixels[index];
        int want = index % 4 == 3 ? 255 : 128;

        CHECK(std::abs(channel - want) <= 2);
    }
}


TEST_CASE("a PNG and a JPEG give their sides") {
    auto png = platform::measure(edgePng());
    REQUIRE(png.ok());
    CHECK(png.value().width == 4);
    CHECK(png.value().height == 3);

    auto photo = platform::measure(jpeg());
    REQUIRE(photo.ok());
    CHECK(photo.value().width == 8);
    CHECK(photo.value().height == 8);
}


TEST_CASE("a PNG with damaged pixels still gives its sides") {
    // A byte in the middle of the picture data, which starts 41 bytes in.
    Bytes file = edgePng();
    file[60] ^= 1;
    REQUIRE_FALSE(platform::decode(file).ok());

    auto sides = platform::measure(file);
    REQUIRE(sides.ok());
    CHECK(sides.value().width == 4);
}


TEST_CASE("sides over the limit, or of no picture, aren't given") {
    auto wide = platform::measure(widePng());
    REQUIRE_FALSE(wide.ok());
    CHECK(wide.error().code == "range");

    auto none = platform::measure(Bytes{'n', 'o'});
    REQUIRE_FALSE(none.ok());
    CHECK(none.error().code == "invalid");
}


TEST_CASE("a side of 16,384 reads") {
    auto picture = platform::decode(written(flat(16384, 1, 50)));

    REQUIRE(picture.ok());
    CHECK(picture.value().width == 16384);
}


TEST_CASE("a side over 16,384 is out of range to read or write") {
    CHECK(refusal(widePng()) == "range");

    for (const Picture& picture : {flat(16385, 1, 0), flat(1, 16385, 0)}) {
        auto file = platform::encode(picture);

        REQUIRE_FALSE(file.ok());
        CHECK(file.error().code == "range");
    }
}


TEST_CASE("a picture with no pixels, or too few, isn't written") {
    Picture few = flat(2, 2, 0);
    few.pixels.pop_back();

    for (const Picture& picture : {Picture{}, few, Picture{-1, -1, Bytes(4)}}) {
        auto file = platform::encode(picture);

        REQUIRE_FALSE(file.ok());
        CHECK(file.error().code == "invalid");
    }
}


TEST_CASE("a picture reads on a thread nobody has started COM on") {
    Bytes file = jpeg();
    std::string code = "not run";

    std::thread([&] { code = refusal(file); }).join();

    CHECK(code == "");
}


TEST_CASE("two pictures that match differ by nothing") {
    auto difference = orrery::differ(flat(4, 3, 90), flat(4, 3, 90));

    REQUIRE(difference.ok());
    CHECK(difference.value().mean == 0);
    CHECK(difference.value().worst == 0);
    CHECK(difference.value().share == 0);
}


TEST_CASE("one pixel of four changed by 20 gives a mean of 5") {
    Picture changed = flat(2, 2, 100);
    changed.pixels[4] = 120;
    changed.pixels[5] = 90;

    auto difference = orrery::differ(flat(2, 2, 100), changed);

    REQUIRE(difference.ok());
    CHECK(difference.value().mean == 5);
    CHECK(difference.value().worst == 20);
    CHECK(difference.value().share == 0.25);
}


TEST_CASE("a change of 8 isn't loud and a change of 9 is") {
    Picture changed = flat(2, 1, 100);
    changed.pixels[0] = 108;
    changed.pixels[6] = 91;

    CHECK(orrery::loud(flat(2, 1, 100), changed) == std::vector<bool>{false, true});

    auto difference = orrery::differ(flat(2, 1, 100), changed);
    REQUIRE(difference.ok());
    CHECK(difference.value().share == 0.5);
}


TEST_CASE("one step in one channel of one pixel shows in the mean") {
    Picture changed = flat(2, 2, 100);
    changed.pixels[14] = 101;

    auto difference = orrery::differ(flat(2, 2, 100), changed);

    REQUIRE(difference.ok());
    CHECK(difference.value().mean == 0.25);
    CHECK(difference.value().worst == 1);
    CHECK(difference.value().share == 0);
}


TEST_CASE("a change in alpha alone is no difference") {
    Picture changed = flat(2, 2, 100);
    changed.pixels[3] = 0;

    auto difference = orrery::differ(flat(2, 2, 100), changed);

    REQUIRE(difference.ok());
    CHECK(difference.value().worst == 0);
}


TEST_CASE("two empty pictures differ by nothing") {
    auto difference = orrery::differ(Picture{}, Picture{});

    REQUIRE(difference.ok());
    CHECK(difference.value().mean == 0);
    CHECK(difference.value().worst == 0);
    CHECK(difference.value().share == 0);
}


TEST_CASE("pictures of different sizes can't be compared") {
    auto difference = orrery::differ(flat(1920, 1080, 0), flat(1080, 1920, 0));

    REQUIRE_FALSE(difference.ok());
    CHECK(difference.error().code == "mismatch");
    CHECK(difference.error().want == "1920 by 1080");
    CHECK(difference.error().got == "1080 by 1920");
}


TEST_CASE("a picture with too few pixels can't be compared") {
    Picture few = flat(2, 2, 0);
    few.pixels.resize(12);

    Picture full = flat(2, 2, 0);

    for (const auto& difference : {orrery::differ(few, full), orrery::differ(full, few)}) {
        REQUIRE_FALSE(difference.ok());
        CHECK(difference.error().code == "invalid");
    }
}


TEST_CASE("asking where unlike sizes differ throws") {
    CHECK_THROWS_AS(orrery::loud(flat(2, 2, 0), flat(1, 4, 0)), std::invalid_argument);
    CHECK_THROWS_AS(orrery::marked(flat(2, 2, 0), flat(1, 4, 0)), std::invalid_argument);
}


TEST_CASE("the marked picture is the first in grey with red where they differ loudly") {
    Bytes pixels{
        255, 0, 0,   0,   0,   255, 0,   10,  // red and green, both see-through
        0,   0, 255, 255, 200, 200, 200, 255, // blue and grey
    };
    Picture one{2, 2, pixels};
    Picture other = one;
    other.pixels[12] = 0;

    Picture drawn = orrery::marked(one, other);

    CHECK(drawn.width == 2);
    CHECK(drawn.height == 2);
    Bytes want{
        54, 54, 54, 255, 182, 182, 182, 255, // the top row
        18, 18, 18, 255, 255, 0,   0,   255, // the bottom row
    };
    CHECK(drawn.pixels == want);
}
