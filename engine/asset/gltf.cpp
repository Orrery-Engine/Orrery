// Reading a glTF model's triangles into the form the engine bakes. fastgltf parses the file and
// checks that most of it fits together, and then reads without looking, so what its check leaves
// out is checked here before anything is read.
#include "asset/gltf.h"

#include "asset/cache.h"
#include "asset/pictures.h"
#include "asset/source.h"
#include "core/jobs.h"
#include "core/maths.h"
#include "core/platform.h"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>
#include <simdjson.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace orrery {

namespace disk = std::filesystem;
namespace fg = fastgltf;

// What a model has that was left out of it, in words.
using Notes = std::vector<std::string>;

// The most bytes of vertices, indices and parts a model can bake into, 2 GiB. A full source of
// ordinary vertices grows by about half when it's baked, so this leaves such a file room. What it
// stops is a small file that uses one mesh over and over.
constexpr uint64_t bakedLimit = 1ull << 31;

// The most sparse entries all of a file's accessors can claim between them. Each takes a byte of a
// file or more, and fastgltf's check reads every one, however many accessors share the same bytes.
constexpr uint64_t sparseLimit = sourceLimit;

// Marks a node with no parent.
constexpr size_t none = SIZE_MAX;

// Which way this importer bakes. It goes up when the same files would bake into other bytes, so
// that nothing baked the old way is taken from the cache.
constexpr uint32_t importerVersion = 2;


namespace {

// One primitive that can be baked, with the lists it's read from. A list it hasn't got is null.
struct Piece {
    const fg::Accessor* position = nullptr;
    const fg::Accessor* normal = nullptr;
    const fg::Accessor* tangent = nullptr;
    const fg::Accessor* uv = nullptr;
    const fg::Accessor* indices = nullptr;
    size_t vertices = 0, corners = 0; // what one use of it bakes into
    int surface = -1;                 // -1 for a primitive with no material
};

// A mesh, looked over once however many nodes use it.
struct Shape {
    std::vector<Piece> pieces;
    // Primitives that aren't triangles, ones that morph and ones with vertex colours.
    size_t others = 0, morphs = 0, painted = 0;
};

// A piece as one node places it, with where its stretch of the model starts.
struct Use {
    const Piece* piece;
    size_t node;
    uint32_t vertex, first;
};

// Everything a model will hold, counted before room is made for any of it.
struct Layout {
    std::vector<std::optional<Shape>> shapes; // by mesh, which the uses point into
    std::vector<Mat4> worlds;                 // by node
    std::vector<Use> uses;
    size_t vertices = 0, indices = 0, others = 0, morphs = 0, painted = 0;
    uint64_t bytes = 0; // what the vertices, indices and parts bake into

    // A copy's uses would point into the shapes of the one it came from, which may be gone.
    Layout() = default;
    Layout(Layout&&) = default;
    Layout(const Layout&) = delete;
};

} // namespace


// The error for a file that's wrong, from what's wrong with it. The file's name is put in later.
static Error refused(const std::string& wrong) {
    std::string detail = wrong + " Export the model again.";
    return {"invalid", "", detail, "", ""};
}


// The names a file lists as required. fastgltf refuses such a file without saying which it was.
static std::string required(std::span<const std::byte> bytes) {
    auto text = reinterpret_cast<const char*>(bytes.data());
    size_t size = bytes.size();

    // A binary file's JSON is its first chunk, whose length is at byte 12.
    if (size >= 20 && std::memcmp(text, "glTF", 4) == 0) {
        uint32_t length = 0;
        std::memcpy(&length, text + 12, sizeof(length));
        text += 20;
        size = std::min<size_t>(length, size - 20);
    }

    simdjson::dom::parser parser;
    simdjson::padded_string json(text, size);
    simdjson::dom::array list;
    if (parser.parse(json)["extensionsRequired"].get_array().get(list) != simdjson::SUCCESS) {
        return {};
    }

    std::string names;
    for (auto each : list) {
        std::string_view name;
        if (each.get_string().get(name) == simdjson::SUCCESS) {
            names += names.empty() ? "" : ", ";
            names += name;
        }
    }

    return names;
}


// Reads every file the model names into bytes, after the model's own, and puts the data of each
// file in the buffer or picture that names it. A picture's name in the file is lost with that, so
// it becomes the picture's own name. Buffers come before pictures, which is the order the key is
// made in.
static std::optional<Error> attach(fg::Asset& asset, const disk::path& folder, Bytes& bytes) {
    std::vector<std::string> names;
    std::vector<fg::Buffer*> waiting;

    for (auto& buffer : asset.buffers) {
        if (auto* named = std::get_if<fg::sources::URI>(&buffer.data)) {
            names.emplace_back(named->uri->string());
            waiting.push_back(&buffer);
        }
    }

    std::vector<fg::Image*> pictured;

    for (auto& image : asset.images) {
        if (auto* named = std::get_if<fg::sources::URI>(&image.data)) {
            names.emplace_back(named->uri->string());
            pictured.push_back(&image);
        }
    }

    auto files = gather(folder, names, bytes);
    if (!files.ok()) {
        return files.error();
    }

    // The check of the whole file believes a buffer's byteLength when it can't see the data, so the
    // file has to be at least that long before the data goes in.
    for (size_t at = 0; at < waiting.size(); at++) {
        std::span<const std::byte> found = files.value()[at];
        size_t length = waiting[at]->byteLength;
        if (found.size() < length) {
            return refused(names[at] + " is shorter than the model says it is.");
        }

        waiting[at]->data = fg::sources::ByteView{found.first(length), fg::MimeType::GltfBuffer};
    }

    for (size_t at = 0; at < pictured.size(); at++) {
        size_t file = waiting.size() + at;
        pictured[at]->name = names[file];
        pictured[at]->data = fg::sources::ByteView{files.value()[file]};
    }

    return std::nullopt;
}


// The textures a material's four maps name, in the order Maps has them. Null for a map with none.
static std::array<const fg::TextureInfo*, 4> named(const fg::Material& material) {
    auto find = [](const auto& info) -> const fg::TextureInfo* {
        if (!info.has_value()) {
            return nullptr;
        }

        return &*info;
    };

    return {
        find(material.pbrData.baseColorTexture),
        find(material.normalTexture),
        find(material.pbrData.metallicRoughnessTexture),
        find(material.emissiveTexture),
    };
}


// The file as fastgltf holds it, with the files it names, once everything in them that gets read is
// known to be there. What it has that isn't read is added to left.
static Result<fg::Asset> parse(Bytes& bytes, const disk::path& folder, Notes& left) {
    if (bytes.empty()) {
        return refused("The file is empty.");
    }

    auto data = fg::GltfDataBuffer::FromBytes(bytes.data(), bytes.size());
    if (data.error() != fg::Error::None) {
        return Error{"busy", "", "There isn't memory enough to read this file.", "", ""};
    }

    // No options, so fastgltf never opens a file that this one names, and no extensions.
    fg::Parser parser;
    auto loaded = parser.loadGltf(data.get(), {}, fg::Options::None);

    auto failure = loaded.error();
    bool unread = failure == fg::Error::MissingExtensions;
    if (unread || failure == fg::Error::UnknownRequiredExtension) {
        return refused("The model needs what the engine doesn't read: " + required(bytes) + ".");
    }

    if (failure != fg::Error::None) {
        std::string why(fg::getErrorMessage(failure));
        return refused("This isn't a glTF file, or it's damaged. " + why);
    }

    fg::Asset asset = std::move(loaded.get());

    if (auto wrong = attach(asset, folder, bytes)) {
        return *wrong;
    }

    auto say = [&](size_t count, const char* one, const char* many) {
        if (count > 0) {
            left.push_back(std::to_string(count) + " " + (count == 1 ? one : many));
        }
    };
    say(asset.skins.size(), "skin", "skins");
    say(asset.animations.size(), "clip", "clips");

    // Nothing below reads these, and fastgltf's check of them can be made to run for hours: every
    // channel of a clip against every other, every primitive of a mesh for each node with a skin,
    // and the list of extensions for every attribute.
    asset.animations.clear();
    asset.skins.clear();
    asset.extensionsUsed.clear();
    for (auto& node : asset.nodes) {
        node.skinIndex.reset();
    }

    uint64_t sparse = 0;
    for (const auto& accessor : asset.accessors) {
        if (!accessor.sparse.has_value()) {
            continue;
        }

        if (accessor.sparse->count > sparseLimit - sparse) {
            return Error{"range", "", "The model's sparse lists are too long to read.", "", ""};
        }

        sparse += accessor.sparse->count;
    }

    if (auto wrong = fg::validate(asset); wrong != fg::Error::None) {
        std::string why(fg::getErrorMessage(wrong));
        return refused("The file's parts don't fit together. " + why);
    }

    // validate looks at every other index in the file but this one.
    if (asset.defaultScene.has_value() && *asset.defaultScene >= asset.scenes.size()) {
        return refused("The file says to show a scene it hasn't got.");
    }

    size_t blends = 0;
    size_t second = 0;
    for (const auto& material : asset.materials) {
        blends += material.alphaMode == fg::AlphaMode::Blend ? 1 : 0;

        for (const fg::TextureInfo* map : named(material)) {
            second += map && map->texCoordIndex != 0 ? 1 : 0;
        }
    }

    say(blends, "see-through blend", "see-through blends");
    const char* one = "picture on a second set of coordinates";
    const char* many = "pictures on a second set of coordinates";
    say(second, one, many);

    return asset;
}


// A mesh's triangles with their lists, once each list can be read for as long as it says.
static Result<Shape> look(const fg::Asset& asset, const fg::Mesh& mesh) {
    Shape shape;

    for (const auto& primitive : mesh.primitives) {
        if (primitive.type != fg::PrimitiveType::Triangles) {
            shape.others++;
            continue;
        }

        if (!primitive.targets.empty()) {
            shape.morphs++;
        }

        auto find = [&](std::string_view name) -> const fg::Accessor* {
            auto found = primitive.findAttribute(name);
            if (found == primitive.attributes.end()) {
                return nullptr;
            }

            return &asset.accessors[found->accessorIndex];
        };

        if (find("COLOR_0")) {
            shape.painted++;
        }

        Piece piece;
        piece.position = find("POSITION");
        piece.normal = find("NORMAL");
        // Tangents belong to the normals they came with, so flat normals leave them out.
        piece.tangent = piece.normal ? find("TANGENT") : nullptr;
        piece.uv = find("TEXCOORD_0");
        if (primitive.indicesAccessor.has_value()) {
            piece.indices = &asset.accessors[*primitive.indicesAccessor];
        }

        if (!piece.position) {
            return refused("A part has no positions.");
        }

        // An accessor with no buffer view reads as zeros for any count it claims.
        for (auto list : {piece.position, piece.normal, piece.tangent, piece.uv, piece.indices}) {
            if (list && !list->bufferViewIndex.has_value()) {
                return refused("A list of the model's numbers has no data behind it.");
            }
        }

        for (auto list : {piece.normal, piece.tangent, piece.uv}) {
            if (list && list->count != piece.position->count) {
                return refused("A part's lists don't have one entry for each of its positions.");
            }
        }

        if (piece.indices) {
            auto type = piece.indices->componentType;
            bool small = type == fg::ComponentType::UnsignedByte;
            bool middle = type == fg::ComponentType::UnsignedShort;
            bool whole = small || middle || type == fg::ComponentType::UnsignedInt;
            if (!whole || piece.indices->type != fg::AccessorType::Scalar) {
                return refused("A part's indices aren't single unsigned numbers.");
            }
        }

        piece.corners = piece.indices ? piece.indices->count : piece.position->count;
        if (piece.corners % 3 != 0) {
            return refused("A part's corners don't make whole triangles.");
        }

        // With flat normals no two triangles can share a vertex.
        piece.vertices = piece.normal ? piece.position->count : piece.corners;
        if (primitive.materialIndex.has_value()) {
            piece.surface = int(*primitive.materialIndex);
        }

        shape.pieces.push_back(piece);
    }

    return shape;
}


// Where a node puts what's in it, within its parent. Nothing for a matrix that does more than move,
// turn, scale and skew, which Mat4 can't hold.
static std::optional<Mat4> local(const fg::Node& node) {
    Mat4 made;

    if (const auto* matrix = std::get_if<fg::math::nmat4x4>(&node.transform)) {
        for (int column = 0; column < 4; column++) {
            for (int row = 0; row < 4; row++) {
                made.cell[column * 4 + row] = matrix->col(column)[row];
            }
        }

        const double* cell = made.cell;
        if (cell[3] != 0 || cell[7] != 0 || cell[11] != 0 || cell[15] != 1) {
            return std::nullopt;
        }

        return made;
    }

    const auto& parts = std::get<fg::TRS>(node.transform);
    const auto& spin = parts.rotation;
    Quat turn = unit(Quat{spin.x(), spin.y(), spin.z(), spin.w()});
    std::array<Vec3, 4> columns{
        rotate(turn, {parts.scale[0], 0, 0}),
        rotate(turn, {0, parts.scale[1], 0}),
        rotate(turn, {0, 0, parts.scale[2]}),
        Vec3{parts.translation[0], parts.translation[1], parts.translation[2]},
    };

    for (int column = 0; column < 4; column++) {
        made.cell[column * 4] = columns[column].x;
        made.cell[column * 4 + 1] = columns[column].y;
        made.cell[column * 4 + 2] = columns[column].z;
    }

    return made;
}


// The nodes the model starts from: the shown scene's, or with no scenes every node with no parent.
static std::vector<size_t> roots(const fg::Asset& asset) {
    if (!asset.scenes.empty()) {
        const auto& shown = asset.scenes[asset.defaultScene.value_or(0)].nodeIndices;
        return {shown.begin(), shown.end()};
    }

    std::vector<bool> child(asset.nodes.size());
    for (const auto& node : asset.nodes) {
        for (size_t each : node.children) {
            child[each] = true;
        }
    }

    std::vector<size_t> found;
    for (size_t node = 0; node < asset.nodes.size(); node++) {
        if (!child[node]) {
            found.push_back(node);
        }
    }

    return found;
}


// Walks the nodes and counts what the model will hold, refusing it as soon as that's too much.
static Result<Layout> layOut(const fg::Asset& asset) {
    Layout layout;
    layout.shapes.resize(asset.meshes.size());
    layout.worlds.resize(asset.nodes.size());

    // The nodes still to visit, each with its parent. A list of our own, as nodes can be nested
    // deeper than the stack goes. Taken from the back, so they're added last first.
    std::vector<std::pair<size_t, size_t>> open;
    std::vector<size_t> first = roots(asset);
    for (size_t at = first.size(); at > 0; at--) {
        open.push_back({first[at - 1], none});
    }

    std::vector<bool> visited(asset.nodes.size());

    while (!open.empty()) {
        auto [index, parent] = open.back();
        open.pop_back();

        if (visited[index]) {
            return refused("The scene reaches one node twice.");
        }

        visited[index] = true;

        const fg::Node& node = asset.nodes[index];
        auto placed = local(node);
        if (!placed) {
            return refused("A node's matrix isn't a move, turn and scale.");
        }

        layout.worlds[index] = parent == none ? *placed : layout.worlds[parent] * *placed;

        for (size_t at = node.children.size(); at > 0; at--) {
            open.push_back({node.children[at - 1], index});
        }

        if (!node.meshIndex.has_value()) {
            continue;
        }

        std::optional<Shape>& shape = layout.shapes[*node.meshIndex];
        if (!shape) {
            auto looked = look(asset, asset.meshes[*node.meshIndex]);
            if (!looked.ok()) {
                return looked.error();
            }

            shape = std::move(looked.value());
        }

        layout.others += shape->others;
        layout.morphs += shape->morphs;
        layout.painted += shape->painted;

        for (const Piece& piece : shape->pieces) {
            // In 64 bits, and looked at after every piece, so it can't wrap round.
            layout.bytes += sizeof(Part) + uint64_t(piece.vertices) * sizeof(Vertex);
            layout.bytes += uint64_t(piece.corners) * sizeof(uint32_t);
            if (layout.bytes > bakedLimit) {
                const char* detail = "The model bakes into over 2 GiB. Simplify it or copy less.";
                return Error{"range", "", detail, "", ""};
            }

            auto vertex = uint32_t(layout.vertices);
            auto corner = uint32_t(layout.indices);
            layout.uses.push_back({&piece, index, vertex, corner});
            layout.vertices += piece.vertices;
            layout.indices += piece.corners;
        }
    }

    return layout;
}


// Puts a vector into three floats.
static void store(float (&into)[3], Vec3 from) {
    into[0] = float(from.x);
    into[1] = float(from.y);
    into[2] = float(from.z);
}


// Writes one use's vertices and indices into its own stretch of the model, and gives back what's
// wrong with its numbers, or nullptr. It runs inside each, so it mustn't throw or allocate.
static const char* fill(const fg::Asset& asset, const Use& use, const Mat4& matrix, Model& model) {
    Vertex* vertices = model.vertices.data() + use.vertex;
    uint32_t* indices = model.indices.data() + use.first;
    const char* pastLast = "An index points past the last vertex.";
    const Piece& piece = *use.piece;
    const double* cell = matrix.cell;
    Vec3 right{cell[0], cell[1], cell[2]};
    Vec3 up{cell[4], cell[5], cell[6]};
    Vec3 back{cell[8], cell[9], cell[10]};

    // Measured on columns of length 1, as a tiny scale's determinant comes to 0.
    bool mirrored = dot(unit(right), cross(unit(up), unit(back))) < 0;

    // What normals go through, as the positions' matrix leans them under an uneven scale. These
    // point inward under a mirror, so they're turned back.
    double side = mirrored ? -1 : 1;
    Vec3 alongX = cross(up, back) * side;
    Vec3 alongY = cross(back, right) * side;
    Vec3 alongZ = cross(right, up) * side;

    bool flat = !piece.normal;

    for (size_t each = 0; each < piece.vertices; each++) {
        size_t source = each;
        if (flat && piece.indices) {
            source = fg::getAccessorElement<uint32_t>(asset, *piece.indices, each);
        }

        if (source >= piece.position->count) {
            return pastLast;
        }

        Vertex& vertex = vertices[each] = {};
        auto at = fg::getAccessorElement<fg::math::fvec3>(asset, *piece.position, source);
        store(vertex.position, matrix * Vec3{at.x(), at.y(), at.z()});

        if (piece.normal) {
            auto normal = fg::getAccessorElement<fg::math::fvec3>(asset, *piece.normal, source);
            Vec3 leant = alongX * normal.x() + alongY * normal.y() + alongZ * normal.z();
            store(vertex.normal, unit(leant));
        }

        // A part with no tangents keeps zeros, and job 23 works from the picture instead.
        if (piece.tangent) {
            auto tangent = fg::getAccessorElement<fg::math::fvec4>(asset, *piece.tangent, source);
            Vec3 turned = right * tangent.x() + up * tangent.y() + back * tangent.z();
            Vec3 one = unit(turned);

            vertex.tangent[0] = float(one.x);
            vertex.tangent[1] = float(one.y);
            vertex.tangent[2] = float(one.z);
            vertex.tangent[3] = float(tangent.w() * side);
        }

        if (piece.uv) {
            auto uv = fg::getAccessorElement<fg::math::fvec2>(asset, *piece.uv, source);
            vertex.uv[0] = uv.x();
            vertex.uv[1] = uv.y();
        }

        // A huge scale can overflow here even when the file's numbers are all finite.
        for (float number : std::bit_cast<std::array<float, 12>>(vertex)) {
            if (!std::isfinite(number)) {
                return "A vertex has a number that isn't finite, or a scale makes one too big.";
            }
        }
    }

    for (size_t corner = 0; corner < piece.corners; corner++) {
        size_t index = corner;
        if (!flat && piece.indices) {
            index = fg::getAccessorElement<uint32_t>(asset, *piece.indices, corner);
        }

        if (index >= piece.vertices) {
            return pastLast;
        }

        indices[corner] = use.vertex + uint32_t(index);
    }

    for (size_t corner = 0; corner < piece.corners; corner += 3) {
        // A mirror turns a triangle inside out.
        if (mirrored) {
            std::swap(indices[corner + 1], indices[corner + 2]);
        }

        if (!flat) {
            continue;
        }

        Vertex& a = vertices[indices[corner] - use.vertex];
        Vertex& b = vertices[indices[corner + 1] - use.vertex];
        Vertex& c = vertices[indices[corner + 2] - use.vertex];
        Vec3 start{a.position[0], a.position[1], a.position[2]};
        Vec3 first = Vec3{b.position[0], b.position[1], b.position[2]} - start;
        Vec3 second = Vec3{c.position[0], c.position[1], c.position[2]} - start;
        Vec3 face = unit(cross(first, second));

        store(a.normal, face);
        store(b.normal, face);
        store(c.normal, face);
    }

    return nullptr;
}


// What a material says, apart from its pictures. fastgltf has refused any number that isn't finite.
static Surface surface(const fg::Material& material) {
    Surface made;

    for (int channel = 0; channel < 4; channel++) {
        made.colour[channel] = material.pbrData.baseColorFactor[channel];
    }

    for (int channel = 0; channel < 3; channel++) {
        made.glow[channel] = material.emissiveFactor[channel];
    }

    made.metal = material.pbrData.metallicFactor;
    made.rough = material.pbrData.roughnessFactor;
    made.cutout = material.alphaMode == fg::AlphaMode::Mask;

    return made;
}


// The encoded bytes of one of the file's pictures, wherever the file keeps it.
static Result<std::span<const std::byte>> encoded(const fg::Asset& asset, const fg::Image& image) {
    // What a file or a data: name holds, or nothing for a source of another kind.
    auto held = [](const fg::DataSource& source) -> std::span<const std::byte> {
        if (const auto* outside = std::get_if<fg::sources::ByteView>(&source)) {
            return outside->bytes;
        }

        if (const auto* own = std::get_if<fg::sources::Array>(&source)) {
            return {own->bytes.data(), own->bytes.size()};
        }

        return {};
    };

    const auto* viewed = std::get_if<fg::sources::BufferView>(&image.data);
    if (!viewed) {
        return held(image.data);
    }

    const fg::BufferView& view = asset.bufferViews[viewed->bufferViewIndex];
    auto buffer = held(asset.buffers[view.bufferIndex].data);

    // By subtracting, as fastgltf adds the two and the sum can wrap round to something small.
    if (view.byteOffset > buffer.size() || view.byteLength > buffer.size() - view.byteOffset) {
        return refused("A picture runs past the end of its buffer.");
    }

    return buffer.subspan(view.byteOffset, view.byteLength);
}


namespace {

// A model's pictures, and which of them each material's maps use.
struct Pictured {
    std::vector<Picture> pictures;
    std::vector<Maps> maps; // by material
};

} // namespace


// Decodes the pictures the materials name, each once however many of them lead to it.
static Result<Pictured> decodeUsed(const fg::Asset& asset, uint64_t allowed, std::stop_token stop) {
    Pictured made;
    std::vector<pictures::File> files;
    std::vector<int> kept(asset.images.size(), -1); // by image, where its picture will be

    for (const auto& material : asset.materials) {
        Maps maps;
        std::array<int*, 4> slots{&maps.colour, &maps.normal, &maps.rough, &maps.glow};
        auto textures = named(material);

        for (size_t slot = 0; slot < textures.size(); slot++) {
            // A map on a second set of coordinates would be drawn in the wrong place.
            if (!textures[slot] || textures[slot]->texCoordIndex != 0) {
                continue;
            }

            size_t image = *asset.textures[textures[slot]->textureIndex].imageIndex;
            if (kept[image] < 0) {
                auto bytes = encoded(asset, asset.images[image]);
                if (!bytes.ok()) {
                    return bytes.error();
                }

                auto start = reinterpret_cast<const uint8_t*>(bytes.value().data());
                std::string name(asset.images[image].name);
                if (name.empty()) {
                    name = "picture " + std::to_string(image + 1);
                }

                kept[image] = int(files.size());
                files.push_back({{start, bytes.value().size()}, std::move(name)});
            }

            *slots[slot] = kept[image];
        }

        made.maps.push_back(maps);
    }

    auto decoded = pictures::decode(files, allowed, stop);
    if (!decoded.ok()) {
        return decoded.error();
    }

    made.pictures = std::move(decoded.value());
    return made;
}


// The model an opened file describes. left is what was already known to be left out of it.
static Result<Model> bake(const fg::Asset& asset, const Notes& left, std::stop_token stop) {
    const Error stopped{"busy", "", "The bake was stopped.", "", ""};
    if (stop.stop_requested()) {
        return stopped;
    }

    Model model;
    model.skipped = left;

    auto counted = layOut(asset);
    if (!counted.ok()) {
        return counted.error();
    }

    const Layout& layout = counted.value();
    if (layout.uses.empty()) {
        return refused("The model has no triangles to draw.");
    }

    if (stop.stop_requested()) {
        return stopped;
    }

    // Before room is made for the vertices, so that pictures that are refused cost nothing more.
    auto pictured = decodeUsed(asset, bakedLimit - layout.bytes, stop);
    if (!pictured.ok()) {
        return pictured.error();
    }

    model.pictures = std::move(pictured.value().pictures);
    model.vertices.resize(layout.vertices);
    model.indices.resize(layout.indices);
    model.parts.resize(layout.uses.size());

    for (size_t at = 0; at < asset.materials.size(); at++) {
        model.surfaces.push_back(surface(asset.materials[at]));
        model.surfaces.back().maps = pictured.value().maps[at];
    }

    // A part with no material gets a plain surface, which isn't metal. glTF's own words would make
    // it fully metal, and a model nobody has given a material would come in as a mirror.
    int plain = int(model.surfaces.size());
    auto bare = [](const Use& use) { return use.piece->surface < 0; };
    bool wanted = std::ranges::any_of(layout.uses, bare);
    if (wanted) {
        model.surfaces.push_back({});
    }

    // A place for each part's fault, so the one reported doesn't depend on which finished first.
    std::vector<const char*> faults(layout.uses.size());

    each(layout.uses.size(), [&](size_t at) {
        if (stop.stop_requested()) {
            return;
        }

        const Use& use = layout.uses[at];
        int chosen = use.piece->surface < 0 ? plain : use.piece->surface;

        model.parts[at] = {use.first, uint32_t(use.piece->corners), chosen};
        faults[at] = fill(asset, use, layout.worlds[use.node], model);
    });

    // A part that was passed over has nothing in it, so this comes before the model is looked at.
    if (stop.stop_requested()) {
        return stopped;
    }

    for (const char* fault : faults) {
        if (fault) {
            return refused(fault);
        }
    }

    auto say = [&](size_t count, const char* one, const char* many) {
        if (count > 0) {
            model.skipped.push_back(std::to_string(count) + " " + (count == 1 ? one : many));
        }
    };
    say(layout.others, "part that isn't triangles", "parts that aren't triangles");
    say(layout.morphs, "part that morphs", "parts that morph");
    say(layout.painted, "set of vertex colours", "sets of vertex colours");

    // From the baked positions, as the file's own min and max can say anything.
    const float* first = model.vertices.front().position;
    model.box.least = model.box.most = {first[0], first[1], first[2]};
    for (const Vertex& vertex : model.vertices) {
        Vec3 spot{vertex.position[0], vertex.position[1], vertex.position[2]};

        model.box.least = {
            std::min(model.box.least.x, spot.x),
            std::min(model.box.least.y, spot.y),
            std::min(model.box.least.z, spot.z),
        };
        model.box.most = {
            std::max(model.box.most.x, spot.x),
            std::max(model.box.most.y, spot.y),
            std::max(model.box.most.z, spot.z),
        };
    }

    return model;
}


struct Gltf::Held {
    // The model file's name, which refusals give.
    std::string name;
    std::string key;

    // Every file read, which the buffers and pictures that name one point into.
    Bytes bytes;
    fg::Asset asset;
    Notes left;
};


Gltf::Gltf(std::unique_ptr<Held> held) : held(std::move(held)) {}
Gltf::Gltf(Gltf&&) noexcept = default;
Gltf& Gltf::operator=(Gltf&&) noexcept = default;
Gltf::~Gltf() = default;


const std::string& Gltf::key() const { return held->key; }


// Reads the model's file and those it names, checks them, and makes the key from their bytes.
Result<Gltf> Gltf::open(const std::filesystem::path& file) {
    auto held = std::make_unique<Held>();
    held->name = platform::spell(file.filename());

    auto refuse = [&](Error error) {
        error.path = held->name;
        return error;
    };

    auto source = read(file);
    if (!source.ok()) {
        return refuse(source.error());
    }
    held->bytes = std::move(source.value());

    auto parsed = parse(held->bytes, file.parent_path(), held->left);
    if (!parsed.ok()) {
        return refuse(parsed.error());
    }
    held->asset = std::move(parsed.value());

    auto version = std::to_string(importerVersion) + "." + std::to_string(modelVersion);
    auto start = reinterpret_cast<const uint8_t*>(held->bytes.data());
    held->key = orrery::key("model", version, {start, held->bytes.size()});

    // With no buffer or picture in a file of its own, fastgltf has a copy of all that baking reads.
    using View = fg::sources::ByteView;
    auto outside = [](const auto& each) { return std::holds_alternative<View>(each.data); };
    bool buffered = std::ranges::any_of(held->asset.buffers, outside);
    bool pictured = std::ranges::any_of(held->asset.images, outside);
    if (!buffered && !pictured) {
        held->bytes = Bytes(); // = {} would empty the list and keep its room
    }

    return Gltf(std::move(held));
}


// Bakes what was opened, naming the file in whatever goes wrong.
Result<Model> Gltf::bake(std::stop_token stop) const {
    auto model = orrery::bake(held->asset, held->left, stop);
    if (!model.ok()) {
        Error error = model.error();
        error.path = held->name;
        return error;
    }

    return model;
}


// Opens and bakes in one go.
Result<Model> import(const std::filesystem::path& file) {
    auto opened = Gltf::open(file);
    if (!opened.ok()) {
        return opened.error();
    }

    return opened.value().bake();
}

} // namespace orrery
