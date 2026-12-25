// Comparing two pictures, and telling from a file's bytes whether all of it is there and undamaged.
#include "core/picture.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string>

namespace orrery {

// How much red, green and blue count towards a pixel's brightness, in ten thousandths. They're
// the Rec. 709 weights, and they add up to the whole so that white stays 255.
constexpr int redWeight = 2126;
constexpr int greenWeight = 7152;
constexpr int blueWeight = 722;
constexpr int wholeWeight = redWeight + greenWeight + blueWeight;

// The eight bytes every PNG starts with.
constexpr std::array<uint8_t, 8> pngSignature{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};

// The bytes of a PNG chunk that aren't its data: four of length, four of name, four of checksum.
constexpr size_t chunkFrame = 12;

// The polynomial of a PNG chunk's checksum, lowest bit first, from Annex D of the specification.
constexpr uint32_t polynomial = 0xedb88320;

// The bit of a chunk name's first letter that's set, making it a small one, when a reader can skip
// the chunk. PNG specification, section 5.4.
constexpr uint8_t skippable = 0x20;

// The one chunk marked as skippable that the picture needs, as it says what's see-through.
constexpr std::array<uint8_t, 4> transparency{'t', 'R', 'N', 'S'};


// For each value of a byte, what its eight bits do to a checksum.
static constexpr std::array<uint32_t, 256> sumTable() {
    std::array<uint32_t, 256> table{};

    for (uint32_t byte = 0; byte < table.size(); byte++) {
        uint32_t sum = byte;

        for (int bit = 0; bit < 8; bit++) {
            sum = sum & 1 ? polynomial ^ (sum >> 1) : sum >> 1;
        }

        table[byte] = sum;
    }

    return table;
}


// Worked out as the engine is built.
constexpr auto byteSums = sumTable();


// A checksum under way, with these bytes added to it.
static uint32_t added(uint32_t sum, std::span<const uint8_t> bytes) {
    for (uint8_t byte : bytes) {
        sum = byteSums[(sum ^ byte) & 0xff] ^ (sum >> 8);
    }

    return sum;
}


// The checksum a PNG keeps after a chunk, over the chunk's name and data.
static uint32_t checksum(std::span<const uint8_t> name, std::span<const uint8_t> data) {
    uint32_t sum = added(0xffffffff, name);

    return ~added(sum, data);
}


// Whether the chunk of this name is one the picture is made from.
static bool needed(std::span<const uint8_t> name) {
    bool critical = !(name[0] & skippable);

    return critical || std::equal(name.begin(), name.end(), transparency.begin());
}


// Whether this wrong sum is the right one for a needed chunk that one flipped bit has given a
// skippable name, as IDAT turns into iDAT.
static bool renamed(std::span<const uint8_t> name, std::span<const uint8_t> data, uint32_t sum) {
    for (size_t bit = 0; bit < name.size() * 8; bit++) {
        std::array<uint8_t, 4> before{name[0], name[1], name[2], name[3]};
        before[bit / 8] ^= uint8_t(1 << bit % 8);

        if (needed(before) && checksum(before, data) == sum) {
            return true;
        }
    }

    return false;
}


// The number in the four bytes at the front, most significant first, as PNG writes them.
static uint32_t number(std::span<const uint8_t> bytes) {
    return uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16 | uint32_t(bytes[2]) << 8 | bytes[3];
}


// The refusal for a file that stops short, or is neither kind of picture.
static Error unfinished() {
    return {"invalid", "",
            "This isn't a whole PNG or JPEG. "
            "Copy or save the file again.",
            "", ""};
}


// The refusal for a PNG whose picture is in a chunk that doesn't match its checksum.
static Error damaged() {
    return {"invalid", "",
            "This PNG is damaged. "
            "Copy the file again from where it came, or save it again.",
            "", ""};
}


// Whether a picture's pixels are as many as its size says.
bool filled(const Picture& picture) {
    if (picture.width < 0 || picture.height < 0) {
        return false;
    }

    return picture.pixels.size() == uint64_t(picture.width) * uint64_t(picture.height) * 4;
}


// Ok when the chunks after a PNG's signature reach the last one, IEND, and those the picture is
// made from match their checksums.
static Result<Ok> wholeChunks(std::span<const uint8_t> rest) {
    while (rest.size() >= chunkFrame) {
        uint32_t length = number(rest);

        // Compared with what's left, as a length can claim anything.
        if (length > rest.size() - chunkFrame) {
            return unfinished();
        }

        auto name = rest.subspan(4, 4);
        auto data = rest.subspan(8, length);
        uint32_t sum = number(rest.subspan(8 + length));

        // A wrong sum elsewhere is let through, as some honest pictures have one.
        if (checksum(name, data) != sum && (needed(name) || renamed(name, data, sum))) {
            return damaged();
        }

        if (rest[4] == 'I' && rest[5] == 'E' && rest[6] == 'N' && rest[7] == 'D') {
            return Ok{};
        }

        rest = rest.subspan(chunkFrame + length);
    }

    return unfinished();
}


// How many bytes of picture data come before the next marker.
static size_t scanLength(std::span<const uint8_t> rest) {
    for (size_t index = 0; index + 1 < rest.size(); index++) {
        if (rest[index] != 0xff) {
            continue;
        }

        // FF 00 is a data byte of FF, FF FF is padding, and D0 to D7 restart within the data.
        uint8_t next = rest[index + 1];
        bool data = next == 0x00 || next == 0xff || (next >= 0xd0 && next <= 0xd7);
        if (!data) {
            return index;
        }
    }

    return rest.size();
}


// Whether the segments after a JPEG's first two bytes reach its end marker. It walks them by their
// lengths, as a thumbnail inside one carries an end marker of its own.
static bool wholeSegments(std::span<const uint8_t> rest) {
    while (rest.size() >= 2 && rest[0] == 0xff) {
        uint8_t marker = rest[1];

        // Any number of FF bytes can pad the way to a marker.
        if (marker == 0xff) {
            rest = rest.subspan(1);
            continue;
        }

        if (marker == 0xd9) {
            return true;
        }

        if (rest.size() < 4) {
            return false;
        }

        // A segment's length counts its own two bytes and not the two of the marker.
        size_t length = size_t(rest[2]) << 8 | rest[3];
        if (length < 2 || length > rest.size() - 2) {
            return false;
        }

        rest = rest.subspan(2 + length);

        // Picture data follows a start of scan, with no length of its own.
        if (marker == 0xda) {
            rest = rest.subspan(scanLength(rest));
        }
    }

    return false;
}


// Which kind of picture the bytes start as.
Result<Format> format(std::span<const uint8_t> file) {
    auto first = file.first(std::min(file.size(), pngSignature.size()));
    if (std::ranges::equal(first, pngSignature)) {
        return Format::png;
    }

    if (file.size() >= 2 && file[0] == 0xff && file[1] == 0xd8) {
        return Format::jpeg;
    }

    return unfinished();
}


// Ok for a PNG or a JPEG with nothing missing and no damage its checksums show. Anything after the
// end is left alone.
Result<Ok> whole(std::span<const uint8_t> file) {
    auto kind = format(file);
    if (!kind.ok()) {
        return kind.error();
    }

    if (kind.value() == Format::png) {
        return wholeChunks(file.subspan(pngSignature.size()));
    }

    if (wholeSegments(file.subspan(2))) {
        return Ok{};
    }

    return unfinished();
}


// Why two pictures can't be compared, if they can't.
static std::optional<Error> refusal(const Picture& one, const Picture& other) {
    if (!filled(one) || !filled(other)) {
        return Error{"invalid", "",
                     "A picture's pixels don't match its size. Fill it again, four "
                     "bytes for each pixel.",
                     "", ""};
    }

    if (one.width != other.width || one.height != other.height) {
        auto size = [](const Picture& picture) { return std::to_string(picture.width) + " by " + std::to_string(picture.height); };

        return Error{"mismatch", "",
                     "The two pictures are different sizes. Make both at one size, "
                     "then compare them again.",
                     size(one), size(other)};
    }

    return std::nullopt;
}


// The largest of the red, green and blue differences at the pixel that starts at this byte.
static int apart(const Picture& one, const Picture& other, size_t start) {
    int largest = 0;

    for (size_t channel = start; channel < start + 3; channel++) {
        largest = std::max(largest, std::abs(one.pixels[channel] - other.pixels[channel]));
    }

    return largest;
}


// For each pixel, whether the two differ loudly there.
std::vector<bool> loud(const Picture& one, const Picture& other) {
    if (auto error = refusal(one, other)) {
        throw std::invalid_argument(error->detail);
    }

    std::vector<bool> marks(one.pixels.size() / 4);

    for (size_t pixel = 0; pixel < marks.size(); pixel++) {
        marks[pixel] = apart(one, other, pixel * 4) > loudness;
    }

    return marks;
}


// The mean, the worst and the loud share of the differences between two pictures.
Result<Difference> differ(const Picture& one, const Picture& other) {
    if (auto error = refusal(one, other)) {
        return *error;
    }

    // Two pictures of no pixels differ by nothing, and dividing by none would give NaN.
    size_t count = one.pixels.size() / 4;
    if (count == 0) {
        return Difference{};
    }

    // Whole numbers, divided once at the end, so the answer never depends on the order.
    uint64_t total = 0;
    Difference difference;

    for (size_t start = 0; start < one.pixels.size(); start += 4) {
        int step = apart(one, other, start);

        total += step;
        difference.worst = std::max(difference.worst, step);
    }

    auto marks = loud(one, other);
    auto louder = std::count(marks.begin(), marks.end(), true);

    difference.mean = double(total) / double(count);
    difference.share = double(louder) / double(count);

    return difference;
}


// The first picture in grey, with red where the two differ loudly. Every pixel comes out opaque.
Picture marked(const Picture& one, const Picture& other) {
    auto marks = loud(one, other);
    Picture drawn = one;

    for (size_t pixel = 0; pixel < marks.size(); pixel++) {
        uint8_t* colour = &drawn.pixels[pixel * 4];

        // Half the whole weight is added so that the division rounds to the nearest step.
        int grey = (colour[0] * redWeight + colour[1] * greenWeight + colour[2] * blueWeight + wholeWeight / 2) / wholeWeight;

        colour[0] = uint8_t(marks[pixel] ? 255 : grey);
        colour[1] = uint8_t(marks[pixel] ? 0 : grey);
        colour[2] = uint8_t(marks[pixel] ? 0 : grey);
        colour[3] = 255;
    }

    return drawn;
}

} // namespace orrery
