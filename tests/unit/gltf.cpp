#include "asset/gltf.h"
#include "core/maths.h"
#include "core/picture.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

using orrery::Gltf;
using orrery::Model;
using orrery::Result;
using orrery::Vec3;
using orrery::Vertex;
namespace files = std::filesystem;

namespace {

// The buffers of box.gltf, one for each thing a box has, in the file's order.
enum Stream { positions, normals, tangents, uvs, indices };

} // namespace


static files::path sample(const char* name) {
    auto folder = files::path(__FILE__).parent_path();
    return folder / "models" / name;
}


static std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}


// The folder spill writes in, deleted when the program ends. Its name isn't the one earlier builds
// left behind, so that a process ID used again can't take one of those with it.
struct Spilled {
    files::path folder = files::temp_directory_path() / ("orrery spill " + std::to_string(orrery::platform::pid()));

    ~Spilled() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }
};


// Writes a file of this test's own and gives back where it is.
static files::path spill(const std::string& bytes, const char* name = "model.gltf") {
    static const Spilled spilled;

    files::create_directories(spilled.folder);
    std::ofstream(spilled.folder / name, std::ios::binary) << bytes;

    return spilled.folder / name;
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


TEST_CASE("vertex colours are named for each part that has them") {
    std::string painted = boxWith("\"TEXCOORD_0\":3", "\"TEXCOORD_0\":3,\"COLOR_0\":2");
    auto once = read(painted);
    REQUIRE(once.ok());

    CHECK(once.value().vertices.size() == 24);
    CHECK(once.value().skipped == std::vector<std::string>{"1 set of vertex colours"});

    auto text = change(painted, "{\"mesh\":0}", "{\"mesh\":0},{\"mesh\":0}");
    auto twice = read(change(text, "{\"nodes\":[0]}", "{\"nodes\":[0,1]}"));
    REQUIRE(twice.ok());

    CHECK(twice.value().skipped == std::vector<std::string>{"2 sets of vertex colours"});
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


namespace {

// A folder of a test's own with a model's folder inside it, so that there's somewhere outside.
struct Folders {
    files::path root, model;
    std::vector<files::path> junctions;

    Folders() {
        static int made = 0;
        auto own = "orrery named " + std::to_string(orrery::platform::pid());
        root = files::temp_directory_path() / (own + " " + std::to_string(made++));
        model = root / "model";
        files::remove_all(root);
        files::create_directories(model);
    }

    // Junctions go first, so that cleaning up can't follow one.
    ~Folders() {
        std::error_code ignored;
        for (const auto& each : junctions) {
            files::remove(each, ignored);
        }
        files::remove_all(root, ignored);
    }

    files::path write(const files::path& at, const std::string& bytes) const {
        files::create_directories((root / at).parent_path());
        std::ofstream(root / at, std::ios::binary) << bytes;

        return root / at;
    }

    void join(const files::path& at, const files::path& target) {
        files::path link = (root / at).make_preferred();
        files::path to = (root / target).make_preferred();
        auto command = L"mklink /J \"" + link.native() + L"\" \"" + to.native() + L"\" >nul";
        REQUIRE(_wsystem(command.c_str()) == 0);
        junctions.push_back(link);
    }
};

} // namespace


// The data of box.glb, which is every one of the box's lists end to end.
static std::string data() {
    std::string whole = slurp(sample("box.glb"));
    uint32_t length = 0;
    std::memcpy(&length, &whole[12], sizeof(length));

    return whole.substr(28 + length);
}


// The box as a .gltf whose one buffer is in the file it names.
static std::string naming(const std::string& name) {
    std::string whole = slurp(sample("box.glb"));
    uint32_t length = 0;
    std::memcpy(&length, &whole[12], sizeof(length));
    std::string uri = "\"buffers\":[{\"uri\":\"" + name + "\",";

    return change(whole.substr(20, length), "\"buffers\":[{", uri);
}


// The box with its data inside it and a picture that names a file.
static std::string picturing(const std::string& name) {
    std::string images = "\"images\": [{\"uri\":\"" + name + "\"}],\n  \"asset\"";
    return boxWith("\"asset\"", images);
}


static void checkRefusedNaming(const files::path& file, const char* code, const std::string& name) {
    auto model = orrery::import(file);
    REQUIRE_FALSE(model.ok());

    CHECK(model.error().code == code);
    CHECK(model.error().path == "box.gltf");
    CHECK(model.error().detail.find(name) != std::string::npos);
}


TEST_CASE("a model naming a buffer or a picture that isn't there is refused") {
    Folders folders;

    auto file = folders.write("model/box.gltf", naming("gone.bin"));
    checkRefusedNaming(file, "notFound", "gone.bin");

    file = folders.write("model/box.gltf", picturing("gone.png"));
    checkRefusedNaming(file, "notFound", "gone.png");
}


TEST_CASE("a box with its data in a file of its own comes in as the box does") {
    auto box = orrery::import(sample("box.gltf"));
    REQUIRE(box.ok());

    // Each pair is the name as the file writes it and where the data lies.
    const char* cases[][2] = {
        {"box.bin", "box.bin"},               // beside the model
        {"below/box.bin", "below/box.bin"},   // in a folder below
        {"my%20box.bin", "my box.bin"},       // a space
        {"./box.bin", "box.bin"},             // as some exporters write it
        {"b\xc3\xb8x.bin", "b\xc3\xb8x.bin"}, // not ASCII
        {"b%C3%B8x.bin", "b\xc3\xb8x.bin"},   // and the same with percents
    };

    for (const auto& [written, place] : cases) {
        CAPTURE(written);
        Folders folders;
        auto spelled = std::u8string(reinterpret_cast<const char8_t*>(place));
        folders.write(files::path("model") / spelled, data());

        auto model = orrery::import(folders.write("model/box.gltf", naming(written)));
        REQUIRE(model.ok());
        CHECK(orrery::pack(model.value()) == orrery::pack(box.value()));
    }
}


TEST_CASE("a name that could lead out of the folder is refused, though a good file is there") {
    Folders folders;
    folders.write("box.bin", data());
    folders.write("model/box.bin", data());
    folders.write("model/box.bin:x", data());
    folders.write("model/sub/box.bin", data());

    std::string outside = (folders.root / "box.bin").generic_string();
    std::vector<std::string> names{
        "../box.bin",
        "%2e%2e/box.bin",
        "%2E%2E%2Fbox.bin",
        "..%5Cbox.bin",
        "sub/../../box.bin",
        "./../box.bin",
        outside,
        "file:///" + outside,
        "http://localhost/box.bin",
        "box.bin:x",
        "sub%5Cbox.bin",
        "sub\\\\box.bin",
        "/box.bin",
        "//localhost/share/box.bin",
        "sub//box.bin",
        "sub/",
        "box.bin.",
        "box.bin ",
        "sub./box.bin",
        "sub /box.bin",
        "box%00.bin",
        "box\\u0001.bin",
        "box\\\".bin",
        "box<.bin",
        "box>.bin",
        "box|.bin",
        "box%3F.bin",
        "box*.bin",
        "%FF.bin",
        "%C0%AF.bin",
        std::string(2000, 'a'),
    };

    for (const auto& name : names) {
        CAPTURE(name);
        auto file = folders.write("model/box.gltf", naming(name));
        checkRefusedNaming(file, "invalid", "");

        file = folders.write("model/box.gltf", picturing(name));
        checkRefusedNaming(file, "invalid", "");

        // A name is as long as the file cares to make it, and this goes to whoever reads faults.
        CHECK(orrery::import(file).error().detail.size() < 1000);
    }
}


TEST_CASE("a junction inside the model's folder isn't followed out of it") {
    Folders folders;
    folders.write("outside/box.bin", data());
    folders.join("model/out", "outside");

    auto file = folders.write("model/box.gltf", naming("out/box.bin"));
    checkRefusedNaming(file, "invalid", "out/box.bin");
}


TEST_CASE("a file with a second name somewhere else is refused") {
    Folders folders;
    auto secret = folders.write("secret.bin", data());
    files::create_hard_link(secret, folders.model / "box.bin");

    auto file = folders.write("model/box.gltf", naming("box.bin"));
    checkRefusedNaming(file, "invalid", "box.bin");
}


TEST_CASE("a named file that's a link is refused, and so is a model that is one") {
    Folders folders;
    auto target = folders.write("box.bin", data());
    auto real = folders.write("real.gltf", slurp(sample("box.gltf")));

    std::error_code refused;
    files::create_symlink(target, folders.model / "box.bin", refused);
    if (refused) {
        MESSAGE("NOT CHECKED: Windows wouldn't make a file link: " << refused.message());
        return;
    }

    auto file = folders.write("model/box.gltf", naming("box.bin"));
    checkRefusedNaming(file, "invalid", "box.bin");

    files::remove(file);
    files::create_symlink(real, file);
    checkRefusedNaming(file, "invalid", "");
}


TEST_CASE("a named file that's too short, a folder, a device or held is refused") {
    Folders folders;
    auto file = folders.write("model/box.gltf", naming("box.bin"));

    folders.write("model/box.bin", data().substr(0, 100));
    checkRefusedNaming(file, "invalid", "box.bin");

    files::remove(folders.model / "box.bin");
    files::create_directory(folders.model / "box.bin");
    checkRefusedNaming(file, "invalid", "box.bin");

    for (const char* device : {"NUL", "CON", "NUL/box.bin"}) {
        CAPTURE(device);
        auto model = orrery::import(folders.write("model/box.gltf", naming(device)));
        REQUIRE_FALSE(model.ok());
        CAPTURE(model.error().code);
        CAPTURE(model.error().detail);
        CHECK((model.error().code == "invalid" || model.error().code == "notFound"));
    }

    files::remove(folders.model / "box.bin");
    folders.write("model/box.bin", data());
    auto held = orrery::platform::lock(folders.model / "box.bin");
    REQUIRE(held.ok());
    checkRefusedNaming(folders.write("model/box.gltf", naming("box.bin")), "busy", "box.bin");
}


TEST_CASE("files under the limit that are over it together are refused without being read") {
    Folders folders;
    const char* first = "\"buffers\":[{\"uri\":\"b.bin\",\"byteLength\":1},";
    auto two = change(naming("a.bin"), "\"buffers\":[", first);
    auto file = folders.write("model/box.gltf", two);

    std::vector<orrery::platform::Lock> held;
    for (const char* name : {"a.bin", "b.bin"}) {
        auto big = folders.write(files::path("model") / name, "x");
        files::resize_file(big, 600ull << 20);

        // Held, so that reading any of either would say busy.
        auto lock = orrery::platform::lock(big);
        REQUIRE(lock.ok());
        held.push_back(std::move(lock.value()));
    }

    checkRefusedNaming(file, "range", "");
}


// The key of a box whose two pictures are in files holding these.
static std::string keyed(const Folders& folders, const std::string& a, const std::string& b) {
    std::string images = "\"images\":[{\"uri\":\"a.bin\"},{\"uri\":\"b.bin\"}],";
    auto text = change(naming("box.bin"), "\"asset\"", images + "\"asset\"");
    folders.write("model/box.bin", data());
    folders.write("model/a.bin", a);
    folders.write("model/b.bin", b);

    auto opened = Gltf::open(folders.write("model/box.gltf", text));
    REQUIRE(opened.ok());

    return opened.value().key();
}


TEST_CASE("the same files give the same key, and any byte changed or moved gives another") {
    Folders folders;
    std::string first = keyed(folders, "12", "3");

    CHECK(keyed(folders, "12", "3") == first);
    CHECK(keyed(folders, "12", "4") != first);
    CHECK(keyed(folders, "1", "23") != first);
    CHECK(first.starts_with("model-2%2e1-"));
}


TEST_CASE("a bake told to stop gives busy") {
    auto opened = Gltf::open(sample("box.glb"));
    REQUIRE(opened.ok());

    std::stop_source source;
    CHECK(opened.value().bake(source.get_token()).ok());

    source.request_stop();
    auto model = opened.value().bake(source.get_token());
    REQUIRE_FALSE(model.ok());
    CHECK(model.error().code == "busy");
    CHECK(model.error().path == "box.glb");
}


// A picture with a value of its own in every byte but alpha's, counted up from first.
static orrery::Picture counted(int width, int height, int first) {
    orrery::Picture picture{width, height, {}};
    for (int at = 0; at < width * height * 4; at++) {
        picture.pixels.push_back(at % 4 == 3 ? 255 : uint8_t(first + at));
    }

    return picture;
}


static std::string png(const orrery::Picture& picture) {
    auto file = orrery::platform::encode(picture);
    REQUIRE(file.ok());

    return {file.value().begin(), file.value().end()};
}


static std::string inlined(const std::string& bytes, const char* type = "image/png") {
    return std::string("data:") + type + ";base64," + encode(bytes.data(), bytes.size());
}


// The text with these materials, textures and images in it, each a list without its brackets.
static std::string pictured(const std::string& text,      //
                            const std::string& materials, //
                            const std::string& textures,  //
                            const std::string& images) {
    std::string added = "\"materials\":[" + materials + "],";
    added += "\"textures\":[" + textures + "],";
    added += "\"images\":[" + images + "],\"asset\"";

    return change(text, "\"asset\"", added);
}


// A material whose colour is the first texture, and a texture of the first image.
constexpr const char* paint = "{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}}";
constexpr const char* source = "{\"source\":0}";


// The box with one material, whose colour is the one image.
static std::string coloured(const std::string& image) {
    std::string text = box();
    return pictured(text, paint, source, image);
}


// The box with its picture in a buffer of its own, which claims this many bytes, and a view of it.
static std::string viewing(const std::string& picture, size_t claimed, const std::string& view) {
    std::string held = inlined(picture, "application/octet-stream");
    std::string buffer = "{\"byteLength\":" + std::to_string(claimed);
    buffer += ",\"uri\":\"" + held + "\"}";

    std::string text = coloured("{\"bufferView\":5,\"mimeType\":\"image/png\"}");
    std::string views = "\n  ],\n  \"buffers\"";
    text = change(text, views, ",{\"buffer\":5," + view + "}" + views);

    return change(text, "\"}\n  ]\n}", "\"}," + buffer + "\n  ]\n}");
}


// Refused by our own look at the view. Another refusal would be invalid too, as whatever lies where
// a wrong view points is no picture.
static void checkPastEnd(const std::string& text) {
    auto model = read(text);
    REQUIRE_FALSE(model.ok());
    CHECK(model.error().code == "invalid");
    CHECK(model.error().detail.find("past the end of its buffer") != std::string::npos);
}


// A .glb of the box whose one material's colour is the picture, held in the binary chunk.
static std::string binary(const std::string& picture) {
    std::string whole = slurp(sample("box.glb"));
    uint32_t length = 0;
    std::memcpy(&length, &whole[12], sizeof(length));

    std::string held = data();
    std::string view = "},{\"buffer\":0,\"byteOffset\":" + std::to_string(held.size()) +
                       ",\"byteLength\":" + std::to_string(picture.size()) + "}],\"buffers\"";
    std::string json = change(whole.substr(20, length), "}],\"buffers\"", view);
    size_t total = held.size() + picture.size();
    json = change(json, std::to_string(held.size()) + "}]}", std::to_string(total) + "}]}");
    std::string image = "{\"bufferView\":5,\"mimeType\":\"image/png\"}";
    json = pictured(json, paint, source, image);

    held += picture;
    held.resize((held.size() + 3) / 4 * 4, '\0');
    json.resize((json.size() + 3) / 4 * 4, ' ');

    auto number = [](size_t value) {
        auto small = uint32_t(value);
        return std::string(reinterpret_cast<const char*>(&small), sizeof(small));
    };

    std::string header = "glTF" + number(2) + number(28 + json.size() + held.size());
    std::string first = number(json.size()) + "JSON" + json;
    std::string second = number(held.size()) + std::string("BIN\0", 4) + held;

    return header + first + second;
}


static void checkPicture(const Model& model, int at, const orrery::Picture& expected) {
    REQUIRE(at >= 0);
    REQUIRE(size_t(at) < model.pictures.size());
    CHECK(model.pictures[at].width == expected.width);
    CHECK(model.pictures[at].height == expected.height);
    CHECK(model.pictures[at].pixels == expected.pixels);
}


TEST_CASE("a surface points at the picture beside its model") {
    auto picture = counted(4, 4, 7);
    spill(png(picture), "beside.png");

    auto model = read(coloured("{\"uri\":\"beside.png\"}"));
    REQUIRE(model.ok());

    const auto& maps = model.value().surfaces[0].maps;
    CHECK(maps.colour == 0);
    CHECK(maps.normal == -1);
    CHECK(maps.rough == -1);
    CHECK(maps.glow == -1);
    checkPicture(model.value(), 0, picture);
}


TEST_CASE("a picture comes in the same from beside, inline and from a .glb") {
    auto picture = counted(4, 4, 7);
    std::string file = png(picture);

    // Far longer than the picture needs, so that Windows takes the memory back the moment it's let
    // go, and reading it after that ends the test.
    spill(file + std::string(8 << 20, '\0'), "long.png");

    auto beside = read(coloured("{\"uri\":\"long.png\"}"));
    // The type is wrong on purpose, as the bytes say what a picture is.
    auto inside = read(coloured("{\"uri\":\"" + inlined(file, "image/jpeg") + "\"}"));
    auto viewed = read(viewing(file, file.size(), "\"byteLength\":" + std::to_string(file.size())));
    auto packed = orrery::import(spill(binary(file), "pictured.glb"));
    REQUIRE(beside.ok());
    REQUIRE(inside.ok());
    REQUIRE(viewed.ok());
    REQUIRE(packed.ok());

    checkPicture(beside.value(), 0, picture);
    auto bytes = orrery::pack(beside.value());
    CHECK(orrery::pack(inside.value()) == bytes);
    CHECK(orrery::pack(viewed.value()) == bytes);
    CHECK(orrery::pack(packed.value()) == bytes);
}


TEST_CASE("a picture's view that runs past what its buffer holds is refused") {
    std::string file = png(counted(4, 4, 7));
    size_t size = file.size();

    // One byte over, in a buffer that claims that byte too.
    std::string over = "\"byteLength\":" + std::to_string(size + 1);
    checkPastEnd(viewing(file, size + 1, over));
}


TEST_CASE("a picture's view whose end wraps round is refused") {
    std::string file = png(counted(4, 4, 7));
    size_t size = file.size();

    // An offset and a length whose sum wraps round to 16.
    const char* round = "\"byteOffset\":18446744073709551600,\"byteLength\":32";
    checkPastEnd(viewing(file, size, round));
}


TEST_CASE("a changed picture gives another key") {
    auto keyOf = [](int first) {
        spill(png(counted(4, 4, first)), "keyed.png");
        auto opened = Gltf::open(spill(coloured("{\"uri\":\"keyed.png\"}")));
        REQUIRE(opened.ok());

        return opened.value().key();
    };

    CHECK(keyOf(1) != keyOf(2));
}


// Four images inline, each 2 by 2 and counted from a value of its own.
static std::string four() {
    std::string images;
    for (int first : {10, 60, 110, 160}) {
        images += images.empty() ? "" : ",";
        images += "{\"uri\":\"" + inlined(png(counted(2, 2, first))) + "\"}";
    }

    // Each map names the texture at the other end of the list from where it'd be kept.
    const char* material = "{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":3},"
                           "\"metallicRoughnessTexture\":{\"index\":1}},"
                           "\"normalTexture\":{\"index\":2},\"emissiveTexture\":{\"index\":0}}";
    const char* textures = "{\"source\":0},{\"source\":1},{\"source\":2},{\"source\":3}";

    return pictured(box(), material, textures, images);
}


TEST_CASE("each of the four maps gets the picture its material names for it") {
    auto model = read(four());
    REQUIRE(model.ok());
    const auto& maps = model.value().surfaces[0].maps;

    checkPicture(model.value(), maps.colour, counted(2, 2, 160));
    checkPicture(model.value(), maps.normal, counted(2, 2, 110));
    checkPicture(model.value(), maps.rough, counted(2, 2, 60));
    checkPicture(model.value(), maps.glow, counted(2, 2, 10));
}


TEST_CASE("a model with several pictures packs to the same bytes every time") {
    auto first = read(four());
    auto second = read(four());
    REQUIRE(first.ok());
    REQUIRE(second.ok());

    CHECK(orrery::pack(first.value()) == orrery::pack(second.value()));
}


TEST_CASE("one picture used by two surfaces is kept once") {
    std::string image = "{\"uri\":\"" + inlined(png(counted(4, 4, 7))) + "\"}";
    const char* materials = "{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0}}},"
                            "{\"emissiveTexture\":{\"index\":1}}";
    const char* textures = "{\"source\":0},{\"source\":0}";

    auto model = read(pictured(box(), materials, textures, image));
    REQUIRE(model.ok());

    CHECK(model.value().pictures.size() == 1);
    CHECK(model.value().surfaces[0].maps.colour == 0);
    CHECK(model.value().surfaces[1].maps.glow == 0);
}


TEST_CASE("a picture no material names isn't decoded") {
    std::string images = "{\"uri\":\"" + inlined("not a picture") + "\"},";
    images += "{\"uri\":\"" + inlined(png(counted(4, 4, 7))) + "\"}";
    const char* material = "{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":1}}}";
    const char* textures = "{\"source\":0},{\"source\":1}";

    auto model = read(pictured(box(), material, textures, images));
    REQUIRE(model.ok());

    CHECK(model.value().pictures.size() == 1);
}


TEST_CASE("a picture that won't decode is refused with its name") {
    spill("not a picture", "bad.png");

    // Each pair is an image and what the refusal calls it.
    const std::pair<std::string, const char*> cases[] = {
        {"{\"uri\":\"bad.png\"}", "bad.png"},
        {"{\"name\":\"paint\",\"uri\":\"" + inlined("not a picture") + "\"}", "paint"},
        {"{\"uri\":\"" + inlined("not a picture") + "\"}", "picture 1"},
    };

    for (const auto& [image, name] : cases) {
        CAPTURE(name);
        auto model = read(coloured(image));
        REQUIRE_FALSE(model.ok());

        CHECK(model.error().code == "invalid");
        CHECK(model.error().path == "model.gltf");
        CHECK(model.error().detail.find(name) != std::string::npos);
    }
}


TEST_CASE("a picture 8192 wide comes in 4096 wide") {
    std::string image = "{\"uri\":\"" + inlined(png(counted(8192, 2, 0))) + "\"}";
    auto model = read(coloured(image));
    REQUIRE(model.ok());

    CHECK(model.value().pictures[0].width == 4096);
    CHECK(model.value().pictures[0].height == 1);
}


TEST_CASE("see-through blends and maps on a second set of coordinates are named") {
    std::string image = "{\"uri\":\"" + inlined(png(counted(4, 4, 7))) + "\"}";
    std::string material = "{\"alphaMode\":\"BLEND\",";
    material += "\"emissiveTexture\":{\"index\":0,\"texCoord\":1}}";

    auto once = read(pictured(box(), material, "{\"source\":0}", image));
    REQUIRE(once.ok());
    CHECK(once.value().surfaces[0].maps.glow == -1);
    CHECK(once.value().pictures.empty());
    CHECK(once.value().skipped == std::vector<std::string>{
                                      "1 see-through blend",
                                      "1 picture on a second set of coordinates",
                                  });

    auto twice = read(pictured(box(), material + "," + material, "{\"source\":0}", image));
    REQUIRE(twice.ok());
    CHECK(twice.value().skipped == std::vector<std::string>{
                                       "2 see-through blends",
                                       "2 pictures on a second set of coordinates",
                                   });
}
