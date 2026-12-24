// Comparing two pictures, and telling from a file's bytes whether all of it is there.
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


// Whether a picture's pixels are as many as its size says.
bool filled(const Picture& picture) {
    if (picture.width < 0 || picture.height < 0) {
        return false;
    }

    return picture.pixels.size() == uint64_t(picture.width) * uint64_t(picture.height) * 4;
}


// Whether the chunks after a PNG's signature reach the end of the last one, IEND.
static bool wholeChunks(std::span<const uint8_t> rest) {
    while (rest.size() >= chunkFrame) {
        uint32_t length = uint32_t(rest[0]) << 24 | uint32_t(rest[1]) << 16
                        | uint32_t(rest[2]) << 8 | uint32_t(rest[3]);

        // Compared with what's left, as a length can claim anything.
        if (length > rest.size() - chunkFrame) {
            return false;
        }

        if (rest[4] == 'I' && rest[5] == 'E' && rest[6] == 'N' && rest[7] == 'D') {
            return true;
        }

        rest = rest.subspan(chunkFrame + length);
    }

    return false;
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


// Whether the bytes are a PNG or a JPEG with nothing missing. Anything after the end is left alone.
bool whole(std::span<const uint8_t> file) {
    if (file.size() >= pngSignature.size()
        && std::equal(pngSignature.begin(), pngSignature.end(), file.begin())) {
        return wholeChunks(file.subspan(pngSignature.size()));
    }

    if (file.size() >= 2 && file[0] == 0xff && file[1] == 0xd8) {
        return wholeSegments(file.subspan(2));
    }

    return false;
}


// Why two pictures can't be compared, if they can't.
static std::optional<Error> refusal(const Picture& one, const Picture& other) {
    if (!filled(one) || !filled(other)) {
        return Error{"invalid", "", "A picture's pixels don't match its size. Fill it again, four "
                                    "bytes for each pixel.", "", ""};
    }

    if (one.width != other.width || one.height != other.height) {
        auto size = [](const Picture& picture) {
            return std::to_string(picture.width) + " by " + std::to_string(picture.height);
        };

        return Error{"mismatch", "", "The two pictures are different sizes. Make both at one size, "
                                     "then compare them again.", size(one), size(other)};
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
        int grey = (colour[0] * redWeight + colour[1] * greenWeight + colour[2] * blueWeight
                    + wholeWeight / 2) / wholeWeight;

        colour[0] = uint8_t(marks[pixel] ? 255 : grey);
        colour[1] = uint8_t(marks[pixel] ? 0 : grey);
        colour[2] = uint8_t(marks[pixel] ? 0 : grey);
        colour[3] = 255;
    }

    return drawn;
}

} // namespace orrery
