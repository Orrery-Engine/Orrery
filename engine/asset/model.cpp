// A model's packed form: its lists end to end in the struct's order, each with its count in front,
// all little end first as it lies in memory.
#include "asset/model.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <string_view>

namespace orrery {

// The four bytes every packed model starts with, to tell it from another kind of file.
constexpr char magic[4]{'O', 'M', 'D', 'L'};

// The fewest bytes one of each takes when packed, which a count of them is checked against.
constexpr size_t surfaceBytes = 53;
constexpr size_t pictureBytes = 12; // its two sides and the count of its pixels
constexpr size_t textBytes = 4;     // its length

// The lists a packed model holds, each with its count in front.
constexpr size_t listCount = 6;

// A list of vertices or parts is copied whole, so neither may have a gap in it. A field added to
// one changes its size: check for a gap, and raise modelVersion.
static_assert(sizeof(Vertex) == 48);
static_assert(sizeof(Part) == 12);
static_assert(sizeof(Box) == 48);


// Adds the bytes of a number, or of anything made of numbers with no gaps.
template <class T> static void put(std::vector<uint8_t>& bytes, const T& value) {
    auto start = reinterpret_cast<const uint8_t*>(&value);
    bytes.insert(bytes.end(), start, start + sizeof(T));
}


// Adds a list's count and then the whole of it as it lies in memory.
template <class List> static void putAll(std::vector<uint8_t>& bytes, const List& list) {
    put(bytes, uint32_t(list.size()));

    auto start = reinterpret_cast<const uint8_t*>(list.data());
    bytes.insert(bytes.end(), start, start + list.size() * sizeof(list[0]));
}


namespace {

// Takes packed bytes from the front and never past their end. Asking for more than is left marks
// them as cut, and every read after that gives nothing.
class Reader {
public:
    explicit Reader(std::span<const uint8_t> bytes) : rest(bytes) {}

    // Fills a number, or anything made of numbers with no gaps.
    template <class T> void read(T& value) {
        if (sizeof(T) > rest.size()) {
            stop();
            return;
        }

        std::ranges::copy(rest.first(sizeof(T)), reinterpret_cast<uint8_t*>(&value));
        rest = rest.subspan(sizeof(T));
    }

    // A list's count, or 0 when the bytes left can't hold that many of at least this size.
    size_t count(size_t size) {
        uint32_t claimed = 0;
        read(claimed);

        // Divided, as multiplying what's claimed could wrap round to something small.
        if (claimed > rest.size() / size) {
            stop();
            return 0;
        }

        return claimed;
    }

    // Fills a list that was put whole.
    template <class List> void readAll(List& list) {
        list.resize(count(sizeof(list[0])));
        size_t size = list.size() * sizeof(list[0]);

        std::ranges::copy(rest.first(size), reinterpret_cast<uint8_t*>(list.data()));
        rest = rest.subspan(size);
    }

    bool cut() const { return broken; }
    size_t left() const { return rest.size(); }

private:
    void stop() {
        broken = true;
        rest = {};
    }

    std::span<const uint8_t> rest;
    bool broken = false;
};

} // namespace


// The error for bytes that aren't a whole model, from what's wrong with them.
static Error refused(std::string_view wrong) {
    return {"invalid", "", std::string(wrong) + " Bake the model again from its source.", "", ""};
}


// Whether none of the numbers is infinite or NaN.
template <class Numbers> static bool finite(const Numbers& numbers) {
    return std::ranges::all_of(numbers, [](auto number) { return std::isfinite(number); });
}


// What the model points at and hasn't got, or has as a number that isn't finite. Nothing when
// all of it is there.
static const char* fault(const Model& model) {
    // The renderer is handed these as they are, and the importer's own look at them was before
    // they were stored.
    const char* endless = "A number in the model isn't finite.";

    for (const Vertex& vertex : model.vertices) {
        if (!finite(std::bit_cast<std::array<float, 12>>(vertex))) {
            return endless;
        }
    }

    for (const Surface& surface : model.surfaces) {
        float rest[]{surface.metal, surface.rough};
        if (!finite(surface.colour) || !finite(surface.glow) || !finite(rest)) {
            return endless;
        }
    }

    if (!finite(std::bit_cast<std::array<double, 6>>(model.box))) {
        return endless;
    }

    for (uint32_t index : model.indices) {
        if (index >= model.vertices.size()) {
            return "An index points past the last vertex.";
        }
    }

    for (const Part& part : model.parts) {
        // Added in 64 bits, as the sum can wrap round in 32.
        if (uint64_t(part.first) + part.count > model.indices.size()) {
            return "A part runs past the indices.";
        }

        // The ray tracing takes whole triangles only.
        if (part.count % 3 != 0) {
            return "A part's indices don't make whole triangles.";
        }

        if (part.surface < 0 || size_t(part.surface) >= model.surfaces.size()) {
            return "A part has a surface the model hasn't got.";
        }
    }

    int pictures = int(model.pictures.size());

    for (const Surface& surface : model.surfaces) {
        const Maps& maps = surface.maps;

        for (int map : {maps.colour, maps.normal, maps.rough, maps.glow}) {
            if (map < -1 || map >= pictures) {
                return "A surface's map names a picture the model hasn't got.";
            }
        }
    }

    for (const Picture& picture : model.pictures) {
        if (picture.width > sideLimit || picture.height > sideLimit) {
            return "A picture has a side over the limit.";
        }

        // This refuses a side under 0 too. It comes after the limit, as its multiplication can
        // wrap round with sides near the most an int holds.
        if (!filled(picture)) {
            return "A picture's pixels don't match its sides.";
        }
    }

    return nullptr;
}


// How many bytes the model packs into, to the byte.
static size_t packedSize(const Model& model) {
    size_t size = sizeof(magic) + sizeof(modelVersion) + listCount * sizeof(uint32_t);

    size += model.vertices.size() * sizeof(Vertex);
    size += model.indices.size() * sizeof(uint32_t);
    size += model.parts.size() * sizeof(Part);
    size += model.surfaces.size() * surfaceBytes;

    for (const Picture& picture : model.pictures) {
        size += pictureBytes + picture.pixels.size();
    }

    for (const std::string& text : model.skipped) {
        size += textBytes + text.size();
    }

    return size + sizeof(Box);
}


// The model as bytes.
std::vector<uint8_t> pack(const Model& model) {
    std::vector<uint8_t> bytes;

    // Taken once, as a vector that grows holds its old bytes beside the new while it does.
    bytes.reserve(packedSize(model));

    put(bytes, magic);
    put(bytes, modelVersion);

    putAll(bytes, model.vertices);
    putAll(bytes, model.indices);
    putAll(bytes, model.parts);

    // Field by field, as a Surface has a gap after cutout that holds whatever was there before.
    put(bytes, uint32_t(model.surfaces.size()));
    for (const Surface& surface : model.surfaces) {
        put(bytes, surface.colour);
        put(bytes, surface.glow);
        put(bytes, surface.metal);
        put(bytes, surface.rough);
        put(bytes, surface.maps.colour);
        put(bytes, surface.maps.normal);
        put(bytes, surface.maps.rough);
        put(bytes, surface.maps.glow);
        put(bytes, uint8_t(surface.cutout));
    }

    put(bytes, uint32_t(model.pictures.size()));
    for (const Picture& picture : model.pictures) {
        put(bytes, picture.width);
        put(bytes, picture.height);
        putAll(bytes, picture.pixels);
    }

    put(bytes, uint32_t(model.skipped.size()));
    for (const std::string& text : model.skipped) {
        putAll(bytes, text);
    }

    put(bytes, model.box);

    return bytes;
}


// The model the bytes hold. Nothing in them is believed until it has been checked.
Result<Model> unpack(std::span<const uint8_t> bytes) {
    Reader reader(bytes);

    char start[4]{};
    uint32_t version = 0;
    reader.read(start);
    reader.read(version);

    if (!std::ranges::equal(start, magic)) {
        return refused("These bytes aren't a packed model.");
    }

    if (version != modelVersion) {
        return refused("This model was packed by another version of the engine.");
    }

    Model model;
    reader.readAll(model.vertices);
    reader.readAll(model.indices);
    reader.readAll(model.parts);

    model.surfaces.resize(reader.count(surfaceBytes));
    for (Surface& surface : model.surfaces) {
        reader.read(surface.colour);
        reader.read(surface.glow);
        reader.read(surface.metal);
        reader.read(surface.rough);
        reader.read(surface.maps.colour);
        reader.read(surface.maps.normal);
        reader.read(surface.maps.rough);
        reader.read(surface.maps.glow);

        // Looked at as a byte first, as a bool that holds 2 is undefined.
        uint8_t cutout = 0;
        reader.read(cutout);
        if (cutout > 1) {
            return refused("A surface's cutout is neither yes nor no.");
        }

        surface.cutout = cutout == 1;
    }

    model.pictures.resize(reader.count(pictureBytes));
    for (Picture& picture : model.pictures) {
        reader.read(picture.width);
        reader.read(picture.height);
        reader.readAll(picture.pixels);
    }

    model.skipped.resize(reader.count(textBytes));
    for (std::string& text : model.skipped) {
        reader.readAll(text);
    }

    reader.read(model.box);

    if (reader.cut()) {
        return refused("The packed model is cut short, or a count claims more than it holds.");
    }

    if (reader.left() > 0) {
        return refused("The packed model has bytes left over after its end.");
    }

    if (const char* wrong = fault(model)) {
        return refused(wrong);
    }

    return model;
}

} // namespace orrery
