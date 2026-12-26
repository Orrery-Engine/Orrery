// What a model keeps through its packed bytes, and which bytes are turned away.
#include "asset/model.h"
#include "core/hash.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

using namespace orrery;

// Where things sit in good()'s packed bytes, worked out from the layout.
constexpr size_t versionAt = 4;              // after the four bytes that name the file
constexpr size_t vertexCountAt = 8;          // after the version
constexpr size_t indexCountAt = 12 + 8 * 48; // after 8 vertices of 48 bytes
constexpr size_t indexAt = indexCountAt + 4; // the first of 12 indices
constexpr size_t partCountAt = indexAt + 12 * 4;
constexpr size_t partAt = partCountAt + 4; // first, count and surface, then the second part
constexpr size_t surfaceCountAt = partAt + 2 * 12;
constexpr size_t surfaceAt = surfaceCountAt + 4;
constexpr size_t mapsAt = surfaceAt + 36; // after colour, glow, metal and rough
constexpr size_t cutoutAt = mapsAt + 16;  // after the four maps
constexpr size_t pictureCountAt = surfaceAt + 2 * 53;
constexpr size_t widthAt = pictureCountAt + 4;
constexpr size_t heightAt = widthAt + 4;
constexpr size_t pixelCountAt = heightAt + 4; // then 16 pixels, and a second picture of 24 bytes
constexpr size_t textCountAt = pixelCountAt + 4 + 16 + 24;
constexpr size_t textLengthAt = textCountAt + 4;
constexpr size_t wholeSize = textLengthAt + 4 + 7 + 48; // "2 skins", then the box


// A box's eight corners, two parts, two surfaces and two pictures, with no value left as it was.
static Model good() {
    Model model;

    for (int corner = 0; corner < 8; corner++) {
        float x = corner & 1 ? 2.f : -1.f;
        float y = corner & 2 ? 3.f : -2.f;
        float z = corner & 4 ? 4.f : -3.f;

        model.vertices.push_back({{x, y, z}, {0.6f, 0.8f, 0.5f}, {0.1f, 0.2f, 0.3f, -1}, {x, y}});
    }

    model.indices = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5};
    model.parts = {{0, 6, 1}, {6, 6, 0}};
    model.surfaces = {
        {{0.1f, 0.2f, 0.3f, 0.4f}, {0.5f, 0.6f, 0.7f}, 0.25f, 0.75f, {0, 1, 0, 1}, true},
        {{0.9f, 0.8f, 0.7f, 0.6f}, {2, 3, 4}, 0.5f, 0.125f, {1, 0, 1, 0}, false},
    };
    model.pictures = {
        {2, 2, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}},
        {3, 1, {21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32}},
    };
    model.skipped = {"2 skins"};
    model.box = {{-1, -2, -3}, {2, 3, 4}};

    return model;
}


// good()'s bytes with one value written over them.
template <class T> static std::vector<uint8_t> changed(size_t at, T value) {
    std::vector<uint8_t> bytes = pack(good());
    REQUIRE(bytes.size() == wholeSize);

    std::memcpy(bytes.data() + at, &value, sizeof(T));
    return bytes;
}


// Whether the bytes are refused as invalid, with a detail that mentions this.
static bool refused(const std::vector<uint8_t>& bytes, std::string_view mention) {
    Result<Model> model = unpack(bytes);
    if (model.ok()) {
        return false;
    }

    INFO(model.error().detail);
    CHECK(model.error().path.empty());

    bool mentioned = model.error().detail.find(mention) != std::string::npos;
    return model.error().code == "invalid" && mentioned;
}


// A surface with the gap after cutout filled with this byte.
static void fillGap(Surface& surface, unsigned char with) {
    size_t start = offsetof(Surface, cutout) + sizeof(bool);
    auto bytes = reinterpret_cast<unsigned char*>(&surface);

    std::memset(bytes + start, with, sizeof(Surface) - start);
}


TEST_CASE("a model survives being packed and unpacked") {
    Model sent = good();

    Result<Model> back = unpack(pack(sent));
    REQUIRE(back.ok());
    const Model& model = back.value();

    REQUIRE(model.vertices.size() == sent.vertices.size());
    for (size_t index = 0; index < sent.vertices.size(); index++) {
        const Vertex& got = model.vertices[index];
        const Vertex& want = sent.vertices[index];

        CHECK(std::ranges::equal(got.position, want.position));
        CHECK(std::ranges::equal(got.normal, want.normal));
        CHECK(std::ranges::equal(got.tangent, want.tangent));
        CHECK(std::ranges::equal(got.uv, want.uv));
    }

    CHECK(model.indices == sent.indices);

    REQUIRE(model.parts.size() == sent.parts.size());
    for (size_t index = 0; index < sent.parts.size(); index++) {
        CHECK(model.parts[index].first == sent.parts[index].first);
        CHECK(model.parts[index].count == sent.parts[index].count);
        CHECK(model.parts[index].surface == sent.parts[index].surface);
    }

    REQUIRE(model.surfaces.size() == sent.surfaces.size());
    for (size_t index = 0; index < sent.surfaces.size(); index++) {
        const Surface& got = model.surfaces[index];
        const Surface& want = sent.surfaces[index];

        CHECK(std::ranges::equal(got.colour, want.colour));
        CHECK(std::ranges::equal(got.glow, want.glow));
        CHECK(got.metal == want.metal);
        CHECK(got.rough == want.rough);
        CHECK(got.maps.colour == want.maps.colour);
        CHECK(got.maps.normal == want.maps.normal);
        CHECK(got.maps.rough == want.maps.rough);
        CHECK(got.maps.glow == want.maps.glow);
        CHECK(got.cutout == want.cutout);
    }

    REQUIRE(model.pictures.size() == sent.pictures.size());
    for (size_t index = 0; index < sent.pictures.size(); index++) {
        CHECK(model.pictures[index].width == sent.pictures[index].width);
        CHECK(model.pictures[index].height == sent.pictures[index].height);
        CHECK(model.pictures[index].pixels == sent.pictures[index].pixels);
    }

    CHECK(model.skipped == sent.skipped);
    CHECK(model.box == sent.box);
}


TEST_CASE("a packed model cut short is refused") {
    std::vector<uint8_t> bytes = pack(good());
    REQUIRE(bytes.size() == wholeSize);

    for (size_t length = 0; length < bytes.size(); length++) {
        CAPTURE(length);
        // A copy of its own, so that reading past the end leaves the buffer.
        std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + length);

        CHECK(refused(cut, ""));
    }
}


TEST_CASE("a model packed by another version is refused") {
    std::vector<uint8_t> bytes = changed(versionAt, modelVersion + 1);

    CHECK(refused(bytes, "another version"));
}


TEST_CASE("an index past the last vertex is refused") {
    std::vector<uint8_t> bytes = changed(indexAt, uint32_t(8));

    CHECK(refused(bytes, "index"));
}


TEST_CASE("bytes that aren't a packed model are refused") {
    std::vector<uint8_t> bytes = changed(0, 'x');

    CHECK(refused(bytes, "aren't a packed model"));
}


TEST_CASE("a count of more than the bytes hold is refused before room is made") {
    // Making room for four billion vertices would throw, and the test would fail on that.
    constexpr size_t counts[]{
        vertexCountAt,  indexCountAt, partCountAt, surfaceCountAt, // the mesh
        pictureCountAt, pixelCountAt, textCountAt, textLengthAt,   // pictures and texts
    };

    for (size_t at : counts) {
        CAPTURE(at);
        CHECK(refused(changed(at, uint32_t(0xffffffff)), "cut short"));
    }
}


TEST_CASE("a part that runs past the indices is refused") {
    std::vector<uint8_t> bytes = changed(partAt + 4, uint32_t(13));

    CHECK(refused(bytes, "part"));
}


TEST_CASE("a part whose end wraps round in 32 bits is refused") {
    // 0xfffffffa and the part's count of 6 add up to 0 in 32 bits.
    CHECK(refused(changed(partAt, uint32_t(0xfffffffa)), "part"));
}


TEST_CASE("a part with part of a triangle left over is refused") {
    // The first part's count is 6, so these are one short and two short of two triangles.
    CHECK(refused(changed(partAt + 4, uint32_t(5)), "whole triangles"));
    CHECK(refused(changed(partAt + 4, uint32_t(4)), "whole triangles"));
}


TEST_CASE("a part with a surface the model hasn't got is refused") {
    CHECK(refused(changed(partAt + 8, -1), "surface"));
    CHECK(refused(changed(partAt + 8, 2), "surface"));
}


TEST_CASE("a map naming a picture the model hasn't got is refused") {
    for (size_t at = mapsAt; at < cutoutAt; at += 4) {
        CAPTURE(at);
        CHECK(refused(changed(at, -2), "map"));
        CHECK(refused(changed(at, 2), "map"));
    }

    CHECK(unpack(changed(mapsAt, -1)).ok());
}


TEST_CASE("a picture with an impossible side is refused") {
    CHECK(refused(changed(widthAt, -2), "picture"));
    CHECK(refused(changed(heightAt, -2), "picture"));

    // No pixels is what a width of nought needs, so only the limit on a side can refuse these.
    Model model = good();
    model.pictures = {{sideLimit + 1, 0, {}}, {0, 0, {}}};
    CHECK(refused(pack(model), "picture"));

    model.pictures = {{0, sideLimit + 1, {}}, {0, 0, {}}};
    CHECK(refused(pack(model), "picture"));
}


TEST_CASE("a picture whose pixels don't match its sides is refused") {
    std::vector<uint8_t> bytes = changed(widthAt, 3);

    CHECK(refused(bytes, "picture"));
}


TEST_CASE("a cutout byte of 2 is refused") {
    std::vector<uint8_t> bytes = changed(cutoutAt, uint8_t(2));

    CHECK(refused(bytes, "cutout"));
}


TEST_CASE("bytes left over after a model are refused") {
    std::vector<uint8_t> bytes = pack(good());
    bytes.push_back(0);

    CHECK(refused(bytes, "left over"));
}


TEST_CASE("a model unpacked and packed again gives the same bytes") {
    std::vector<uint8_t> bytes = pack(good());

    Result<Model> back = unpack(bytes);
    REQUIRE(back.ok());

    CHECK(pack(back.value()) == bytes);
}


TEST_CASE("what lies in the gap inside a surface never reaches the bytes") {
    Model one = good();
    Model other = good();
    fillGap(one.surfaces[0], 0xaa);
    fillGap(other.surfaces[0], 0x55);

    CHECK(pack(one) == pack(other));
}


// A size worked out short makes the vector grow, which holds the old bytes beside the new.
TEST_CASE("packing a model takes its room once") {
    std::vector<uint8_t> bytes = pack(good());

    CHECK(bytes.capacity() == bytes.size());
}


// When this fails the layout has moved. Raise modelVersion first, and only then the value here.
TEST_CASE("the packed layout stays where version 1 put it") {
    Model model;
    model.vertices = {{{1, 2, 3}, {4, 5, 6}, {7, 8, 9, 10}, {11, 12}}};
    model.indices = {0};
    model.parts = {{0, 1, 0}};
    model.surfaces = {
        {{13, 14, 15, 16}, {17, 18, 19}, 20, 21, {0, -1, 0, -1}, true},
    };
    model.pictures = {{1, 1, {22, 23, 24, 25}}};
    model.skipped = {"a"};
    model.box = {{26, 27, 28}, {29, 30, 31}};

    std::vector<uint8_t> bytes = pack(model);
    std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());

    CHECK(modelVersion == 1);
    CHECK(bytes.size() == 218);
    CHECK(hex(fnv(text)) == "0963e9a38df0a0fc");
}


TEST_CASE("an empty model survives being packed and unpacked") {
    Result<Model> back = unpack(pack(Model{}));
    REQUIRE(back.ok());

    CHECK(back.value().vertices.empty());
    CHECK(back.value().indices.empty());
    CHECK(back.value().parts.empty());
    CHECK(back.value().surfaces.empty());
    CHECK(back.value().pictures.empty());
    CHECK(back.value().skipped.empty());
    CHECK(back.value().box == Box{});
}


TEST_CASE("a skipped note that isn't ASCII comes back byte for byte") {
    Model model;
    model.skipped = {"2 os d'\xc3\xa9paule", ""};

    Result<Model> back = unpack(pack(model));
    REQUIRE(back.ok());

    CHECK(back.value().skipped == model.skipped);
}


TEST_CASE("a number that isn't finite is refused wherever a packed model holds one") {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float endless = std::numeric_limits<float>::infinity();

    for (float bad : {nan, endless}) {
        CAPTURE(bad);

        for (size_t at = 0; at < sizeof(Vertex) / sizeof(float); at++) {
            CAPTURE(at);
            Model model = good();
            auto bytes = reinterpret_cast<char*>(&model.vertices[7]);
            std::memcpy(bytes + at * sizeof(float), &bad, sizeof(float));

            CHECK(refused(pack(model), "finite"));
        }

        for (size_t at = 0; at < 9; at++) {
            CAPTURE(at);
            Model model = good();
            Surface& surface = model.surfaces[1];
            float* numbers[]{
                &surface.colour[0], &surface.colour[1], &surface.colour[2], //
                &surface.colour[3], &surface.glow[0],   &surface.glow[1],   //
                &surface.glow[2],   &surface.metal,     &surface.rough,
            };
            *numbers[at] = bad;

            CHECK(refused(pack(model), "finite"));
        }

        for (size_t at = 0; at < 6; at++) {
            CAPTURE(at);
            Model model = good();
            Box& box = model.box;
            double* numbers[]{
                &box.least.x, &box.least.y, &box.least.z, //
                &box.most.x,  &box.most.y,  &box.most.z,
            };
            *numbers[at] = bad;

            CHECK(refused(pack(model), "finite"));
        }
    }
}
