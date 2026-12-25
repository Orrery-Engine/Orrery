#include "asset/gltf.h"
#include "core/maths.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <string>
#include <vector>

using orrery::Model;
using orrery::Result;
using orrery::Vec3;
using orrery::Vertex;
namespace files = std::filesystem;

// The buffers of box.gltf, one for each thing a box has, in the file's order.
enum Stream { positions, normals, tangents, uvs, indices };


static files::path sample(const char* name) {
    auto folder = files::path(__FILE__).parent_path();
    return folder / "models" / name;
}


static std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}


// Writes a file of this test's own and gives back where it is.
static files::path spill(const std::string& bytes, const char* name = "model.gltf") {
    auto own = "orrery gltf " + std::to_string(orrery::platform::pid());
    auto folder = files::temp_directory_path() / own;
    files::create_directories(folder);
    std::ofstream(folder / name, std::ios::binary) << bytes;

    return folder / name;
}


static std::string change(std::string text, const std::string& from, const std::string& to) {
    size_t at = text.find(from);
    REQUIRE(at != std::string::npos);

    return text.replace(at, from.size(), to);
}


// Without the carriage returns a checkout on Windows may add, as tests change it by its lines.
static std::string box() {
    std::string text = slurp(sample("box.gltf"));
    std::erase(text, '\r');

    return text;
}


static std::string boxWith(const std::string& from, const std::string& to) {
    std::string text = box();
    return change(text, from, to);
}


static Result<Model> read(const std::string& text) { return orrery::import(spill(text)); }


static std::string encode(const void* data, size_t size) {
    static const char* letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    auto bytes = static_cast<const unsigned char*>(data);
    std::string text;

    for (size_t at = 0; at < size; at += 3) {
        unsigned three = bytes[at] << 16;
        three |= at + 1 < size ? bytes[at + 1] << 8 : 0;
        three |= at + 2 < size ? bytes[at + 2] : 0;

        text += letters[three >> 18];
        text += letters[(three >> 12) & 63];
        text += at + 1 < size ? letters[(three >> 6) & 63] : '=';
        text += at + 2 < size ? letters[three & 63] : '=';
    }

    return text;
}


// The numbers one of a glTF's buffers holds, written over with these from its start.
template <class Number, class List = std::initializer_list<Number>>
static std::string overwrite(std::string text, Stream stream, size_t first, List numbers) {
    size_t start = 0;
    for (int each = 0; each <= stream; each++) {
        start = text.find("base64,", start) + 7;
    }

    size_t end = text.find('"', start);
    std::string bytes;
    unsigned held = 0;
    int bits = 0;

    for (char letter : text.substr(start, end - start)) {
        if (letter == '=') {
            break;
        }

        int value = letter >= 'A' && letter <= 'Z'   ? letter - 'A'
                    : letter >= 'a' && letter <= 'z' ? letter - 'a' + 26
                    : letter >= '0' && letter <= '9' ? letter - '0' + 52
                    : letter == '+'                  ? 62
                                                     : 63;
        held = (held << 6) | value;
        bits += 6;

        if (bits >= 8) {
            bits -= 8;
            bytes += char(held >> bits);
        }
    }

    REQUIRE((first + numbers.size()) * sizeof(Number) <= bytes.size());
    std::memcpy(&bytes[first * sizeof(Number)], numbers.begin(), numbers.size() * sizeof(Number));

    return text.replace(start, end - start, encode(bytes.data(), bytes.size()));
}


static Vec3 spot(const float (&three)[3]) { return {three[0], three[1], three[2]}; }


// Every triangle's corners go round the way its normals point, and away from the middle.
static void checkOutward(const Model& model, Vec3 middle) {
    for (size_t at = 0; at < model.indices.size(); at += 3) {
        const Vertex& a = model.vertices[model.indices[at]];
        const Vertex& b = model.vertices[model.indices[at + 1]];
        const Vertex& c = model.vertices[model.indices[at + 2]];

        Vec3 one = spot(b.position) - spot(a.position);
        Vec3 other = spot(c.position) - spot(a.position);
        Vec3 face = orrery::unit(orrery::cross(one, other));

        CHECK(orrery::dot(face, spot(a.position) - middle) > 0);
        CHECK(orrery::dot(face, spot(a.normal)) == doctest::Approx(1));
        CHECK(orrery::dot(face, spot(b.normal)) == doctest::Approx(1));
        CHECK(orrery::dot(face, spot(c.normal)) == doctest::Approx(1));
    }
}


static void checkRefused(const std::string& text, const char* code) {
    auto model = read(text);
    REQUIRE_FALSE(model.ok());
    CHECK(model.error().code == code);
    CHECK(model.error().path == "model.gltf");
}


TEST_CASE("the box comes in as 24 vertices and 36 indices, half a metre each way") {
    for (const char* name : {"box.gltf", "box.glb"}) {
        CAPTURE(name);
        auto model = orrery::import(sample(name));
        REQUIRE(model.ok());

        CHECK(model.value().vertices.size() == 24);
        CHECK(model.value().indices.size() == 36);
        CHECK(model.value().box.least == Vec3{-0.5, -0.5, -0.5});
        CHECK(model.value().box.most == Vec3{0.5, 0.5, 0.5});
        CHECK(model.value().skipped.empty());
        checkOutward(model.value(), {});
    }
}


TEST_CASE("a node's move is baked into its vertices") {
    auto model = orrery::import(sample("moved.gltf"));
    REQUIRE(model.ok());

    CHECK(model.value().box.least.x == 1.5);
    CHECK(model.value().box.most.x == 2.5);
}


TEST_CASE("two primitives with two materials come in as two parts and two surfaces") {
    auto model = orrery::import(sample("materials.gltf"));
    REQUIRE(model.ok());
    const Model& made = model.value();

    REQUIRE(made.parts.size() == 2);
    REQUIRE(made.surfaces.size() == 2);
    CHECK(made.parts[0].count == 18);
    CHECK(made.parts[1].first == 18);
    CHECK(made.parts[1].surface == 1);
    CHECK(made.surfaces[0].colour[1] == 0);
    CHECK(made.surfaces[0].rough == 0.25f);
    CHECK_FALSE(made.surfaces[0].cutout);
    CHECK(made.surfaces[1].glow[1] == 1);
    CHECK(made.surfaces[1].cutout);
}


TEST_CASE("a material that doesn't say how metal it is comes in as fully metal") {
    auto model = orrery::import(sample("materials.gltf"));
    REQUIRE(model.ok());

    CHECK(model.value().surfaces[0].metal == 1);
    CHECK(model.value().surfaces[1].metal == 0.5f);
    CHECK(model.value().surfaces[1].rough == 1);
}


TEST_CASE("a part with no material gets a plain surface after the file's own") {
    auto text = change(slurp(sample("materials.gltf")), ",\"material\":1", "");
    auto model = read(text);
    REQUIRE(model.ok());

    REQUIRE(model.value().surfaces.size() == 3);
    CHECK(model.value().parts[1].surface == 2);
    CHECK(model.value().surfaces[2].metal == 0);
}


TEST_CASE("a model with a skin and a clip says both were skipped") {
    auto model = orrery::import(sample("skinned.gltf"));
    REQUIRE(model.ok());

    CHECK(model.value().skipped == std::vector<std::string>{"1 skin", "1 clip"});
}


TEST_CASE("a file that isn't glTF is refused with its name") {
    for (const char* text : {"", "shopping list", "{\"list\": []}"}) {
        CAPTURE(text);
        auto model = orrery::import(spill(text, "notes.glb"));
        REQUIRE_FALSE(model.ok());

        CHECK(model.error().code == "invalid");
        CHECK(model.error().path == "notes.glb");
    }
}


TEST_CASE("a model that needs an extension we don't read says which") {
    const char* draco = "\"asset\": {\"version\":\"2.0\"},\n"
                        "  \"extensionsUsed\": [\"KHR_draco_mesh_compression\"],\n"
                        "  \"extensionsRequired\": [\"KHR_draco_mesh_compression\"]";
    auto model = read(boxWith("\"asset\": {\"version\":\"2.0\"}", draco));
    REQUIRE_FALSE(model.ok());

    CHECK(model.error().code == "invalid");
    CHECK(model.error().detail.find("KHR_draco_mesh_compression") != std::string::npos);
}


TEST_CASE("a buffer or a picture that names a file is refused") {
    const char* named = "\"buffers\": [\n{\"byteLength\":4,\"uri\":\"a.bin\"},";
    auto buffer = boxWith("\"buffers\": [", named);
    checkRefused(buffer, "invalid");

    const char* image = "\"images\": [{\"uri\":\"../../secret.png\"}],\n  \"asset\"";
    auto picture = boxWith("\"asset\"", image);
    checkRefused(picture, "invalid");
}


TEST_CASE("the same file gives the same bytes every time") {
    auto first = orrery::import(sample("materials.gltf"));
    auto second = orrery::import(sample("materials.gltf"));
    REQUIRE(first.ok());
    REQUIRE(second.ok());

    CHECK(orrery::pack(first.value()) == orrery::pack(second.value()));
}


TEST_CASE("an accessor with nothing behind it is refused, whatever it counts") {
    for (const char* count : {"24", "4294967295"}) {
        CAPTURE(count);
        const char* backed = "{\"bufferView\":1,\"componentType\":5126,\"count\":24";
        auto bare = std::string("{\"componentType\":5126,\"count\":") + count;
        auto text = boxWith(backed, bare);
        checkRefused(text, "invalid");
    }
}


TEST_CASE("a normal, tangent or UV list shorter than the positions is refused") {
    for (const char* view : {"1", "2", "3"}) {
        CAPTURE(view);
        auto start = std::string("{\"bufferView\":") + view + ",\"componentType\":5126,\"count\":";
        checkRefused(boxWith(start + "24", start + "23"), "invalid");
    }
}


TEST_CASE("an index past the last vertex is refused") {
    auto text = overwrite<uint16_t>(box(), indices, 35, {24});
    checkRefused(text, "invalid");
}


TEST_CASE("indices that aren't single unsigned numbers are refused") {
    checkRefused(boxWith("\"componentType\":5123", "\"componentType\":5122"), "invalid");
    const char* pairs = "\"count\":18,\"type\":\"VEC2\"";
    checkRefused(boxWith("\"count\":36,\"type\":\"SCALAR\"", pairs), "invalid");
}


TEST_CASE("indices or vertices that don't make whole triangles are refused") {
    checkRefused(boxWith("\"count\":36", "\"count\":35"), "invalid");

    // Without indices the vertices are the corners.
    auto text = boxWith(",\"indices\":4", "");
    text = change(text, "\"NORMAL\":1,\"TANGENT\":2,\"TEXCOORD_0\":3", "\"_SPARE\":1");
    checkRefused(change(text, "\"count\":24", "\"count\":23"), "invalid");
}


TEST_CASE("a number that isn't finite is refused wherever it's baked") {
    float nan = std::numeric_limits<float>::quiet_NaN();
    float endless = std::numeric_limits<float>::infinity();

    checkRefused(overwrite<float>(box(), positions, 4, {nan}), "invalid");
    checkRefused(overwrite<float>(box(), normals, 0, {endless}), "invalid");
    checkRefused(overwrite<float>(box(), tangents, 3, {nan}), "invalid");
    checkRefused(overwrite<float>(box(), uvs, 1, {endless}), "invalid");
}


TEST_CASE("a scale that overflows a vertex is refused") {
    std::string huge = "\"nodes\": [\n    {\"scale\":[1e38,1e38,1e38],\"children\":[1]},\n";
    huge += "    {\"scale\":[1e38,1,1],\"mesh\":0}";
    auto text = boxWith("\"nodes\": [\n    {\"mesh\":0}", huge);
    checkRefused(text, "invalid");
}


TEST_CASE("a number too big for a float in the file's text is refused") {
    auto text = change(slurp(sample("materials.gltf")), "[1,0,0,1]", "[1e300,0,0,1]");
    checkRefused(text, "invalid");
}


TEST_CASE("a matrix that isn't only a move, turn and scale is refused") {
    const char* bent = "{\"mesh\":0,\"matrix\":[1,0,0,1,0,1,0,0,0,0,1,0,0,0,0,1]}";
    auto text = boxWith("{\"mesh\":0}", bent);
    checkRefused(text, "invalid");
}


TEST_CASE("a node a scene reaches twice is refused") {
    checkRefused(boxWith("{\"nodes\":[0]}", "{\"nodes\":[0,0]}"), "invalid");

    auto parent = boxWith("{\"mesh\":0}", "{\"children\":[1]},\n    {\"mesh\":0}");
    auto child = change(parent, "{\"nodes\":[0]}", "{\"nodes\":[0,1]}");
    checkRefused(child, "invalid");
}


TEST_CASE("a lie about where something is in the file is refused") {
    checkRefused(boxWith("\"count\":36", "\"count\":39"), "invalid");
    const char* longer = "\"buffer\":4,\"byteLength\":74";
    checkRefused(boxWith("\"buffer\":4,\"byteLength\":72", longer), "invalid");
    checkRefused(boxWith("{\"mesh\":0}", "{\"mesh\":0,\"children\":[0]}"), "invalid");
    checkRefused(boxWith("\"scene\": 0", "\"scene\": 1"), "invalid");
}


TEST_CASE("one mesh used until it would bake past the limit is refused") {
    std::string nodes;
    std::string roots = "0";
    for (int node = 1; node < 100000; node++) {
        nodes += ",{\"mesh\":0}";
        roots += "," + std::to_string(node);
    }

    // 3,000 corners for each use, from a list of indices that says one corner over and over.
    std::string buffer(6000, '\0');
    auto text = boxWith("{\"mesh\":0}", "{\"mesh\":0}" + nodes);
    text = change(text, "{\"nodes\":[0]}", "{\"nodes\":[" + roots + "]}");
    text = change(text, "\"count\":36", "\"count\":3000");
    text = change(text, "\"buffer\":4,\"byteLength\":72", "\"buffer\":4,\"byteLength\":6000");
    size_t start = text.rfind("base64,") + 7;
    text.replace(start, text.find('"', start) - start, encode(buffer.data(), buffer.size()));
    text = change(text, "{\"byteLength\":72,", "{\"byteLength\":6000,");
    text = change(text, "\"NORMAL\":1,", "");

    checkRefused(text, "range");
}


TEST_CASE("sparse lists claiming more than a whole file could hold are refused") {
    auto sparse = "\"type\":\"VEC3\",\"sparse\":{\"count\":2000000000,"
                  "\"indices\":{\"bufferView\":4,\"componentType\":5123},"
                  "\"values\":{\"bufferView\":0}}}";
    checkRefused(boxWith("\"type\":\"VEC3\"}", sparse), "range");
}


TEST_CASE("a sparse list moves the vertices it names") {
    // The first index is 0, and the value for it is the fourth position, half a metre each way.
    auto sparse = "\"max\":[0.5,0.5,0.5],\"sparse\":{\"count\":1,"
                  "\"indices\":{\"bufferView\":5,\"componentType\":5123},"
                  "\"values\":{\"bufferView\":0,\"byteOffset\":36}}}";
    auto text = boxWith("\"max\":[0.5,0.5,0.5]}", sparse);
    std::string views = "{\"buffer\":4,\"byteLength\":72},\n    {\"buffer\":4,\"byteLength\":2}";
    text = change(text, "{\"buffer\":4,\"byteLength\":72}", views);
    auto model = read(text);
    REQUIRE(model.ok());

    CHECK(model.value().vertices[0].position[0] == 0.5f);
    CHECK(model.value().vertices[0].position[1] == 0.5f);
}


TEST_CASE("nodes nested a hundred thousand deep move the box at the bottom by all of them") {
    std::string nodes;
    for (int node = 1; node < 100000; node++) {
        nodes += "{\"translation\":[1,0,0],\"children\":[" + std::to_string(node) + "]},";
    }

    auto model = read(boxWith("{\"mesh\":0}", nodes + "{\"translation\":[1,0,0],\"mesh\":0}"));
    REQUIRE(model.ok());

    CHECK(model.value().box.least.x == 99999.5);
}


TEST_CASE("only the shown scene comes in, and every root when there are no scenes") {
    auto two = boxWith("{\"mesh\":0}", "{\"mesh\":0},\n    {\"mesh\":0,\"translation\":[3,0,0]}");
    auto shown = read(two);
    REQUIRE(shown.ok());
    CHECK(shown.value().parts.size() == 1);

    auto text = change(two, "\"scene\": 0,", "");
    text = change(text, "\"scenes\": [\n    {\"nodes\":[0]}\n  ],", "");
    auto all = read(text);
    REQUIRE(all.ok());
    CHECK(all.value().parts.size() == 2);
}


TEST_CASE("a binary file cut short anywhere is refused") {
    auto whole = slurp(sample("box.glb"));

    for (size_t length = 0; length < whole.size(); length++) {
        CAPTURE(length);
        CHECK_FALSE(orrery::import(spill(whole.substr(0, length), "cut.glb")).ok());
    }
}


TEST_CASE("a mirrored box still has every triangle facing outward") {
    auto model = read(boxWith("{\"mesh\":0}", "{\"mesh\":0,\"scale\":[-1,1,1]}"));
    REQUIRE(model.ok());

    checkOutward(model.value(), {});
    // The first face's tangent was along -Z with w 1, which a mirror turns over.
    CHECK(model.value().vertices[0].tangent[2] == -1);
    CHECK(model.value().vertices[0].tangent[3] == -1);
}


TEST_CASE("a box stretched and turned has normals square to its faces") {
    // Stretched above the turn, so the faces lean and the positions' matrix gives wrong normals.
    std::string leaning = "{\"scale\":[1,2,1],\"children\":[1]},\n";
    leaning += "    {\"mesh\":0,\"rotation\":[0,0,0.3826834,0.9238795]}";
    auto text = boxWith("{\"mesh\":0}", leaning);
    auto model = read(text);
    REQUIRE(model.ok());

    checkOutward(model.value(), {});
}


TEST_CASE("a part with no normals gets flat ones, with corners of its own") {
    for (const char* scale : {"[1,1,1]", "[-1,1,1]"}) {
        CAPTURE(scale);
        auto text = boxWith("\"NORMAL\":1,", "");
        text = change(text, "{\"mesh\":0}", std::string("{\"mesh\":0,\"scale\":") + scale + "}");
        auto model = read(text);
        REQUIRE(model.ok());

        CHECK(model.value().vertices.size() == 36);
        checkOutward(model.value(), {});
        CHECK(model.value().vertices[0].tangent[3] == 0);
    }
}


TEST_CASE("a part with no tangents or UVs gets zeros") {
    auto model = read(boxWith(",\"TANGENT\":2,\"TEXCOORD_0\":3", ""));
    REQUIRE(model.ok());

    CHECK(model.value().vertices[1].tangent[3] == 0);
    CHECK(model.value().vertices[1].uv[0] == 0);
}


TEST_CASE("a strip is left out and named, and the triangles beside it come in") {
    auto strip = "\"indices\":4},{\"attributes\":{\"POSITION\":0},\"mode\":5}]";
    auto model = read(boxWith("\"indices\":4}]", strip));
    REQUIRE(model.ok());

    CHECK(model.value().parts.size() == 1);
    CHECK(model.value().skipped == std::vector<std::string>{"1 part that isn't triangles"});
}


TEST_CASE("a part that morphs comes in at rest and is named") {
    auto model = read(boxWith("\"indices\":4}", "\"indices\":4,\"targets\":[{\"POSITION\":1}]}"));
    REQUIRE(model.ok());

    CHECK(model.value().box.most.x == 0.5);
    CHECK(model.value().skipped == std::vector<std::string>{"1 part that morphs"});
}


TEST_CASE("a model with no triangles left is refused") {
    auto text = boxWith("\"indices\":4}", "\"indices\":4,\"mode\":1}");
    checkRefused(text, "invalid");
}


TEST_CASE("a file over the limit is refused without being read") {
    auto file = spill("x", "huge.glb");
    files::resize_file(file, (1ull << 30) + 1);

    // Nobody else can open it while it's held, so reading any of it would say busy.
    auto held = orrery::platform::lock(file);
    REQUIRE(held.ok());
    auto model = orrery::import(file);

    held.value().reset();
    files::remove(file);

    REQUIRE_FALSE(model.ok());
    CHECK(model.error().code == "range");
    CHECK(model.error().path == "huge.glb");
}


TEST_CASE("a file that's missing or held is told apart") {
    auto file = spill(box(), "held.gltf");
    auto held = orrery::platform::lock(file);
    REQUIRE(held.ok());

    auto busy = orrery::import(file);
    REQUIRE_FALSE(busy.ok());
    CHECK(busy.error().code == "busy");

    auto missing = orrery::import(sample("nothing.glb"));
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().code == "notFound");
}
