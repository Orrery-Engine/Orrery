// Decoding a model's pictures across the cores and halving the ones that are too big. Every size is
// read from the picture's header and added up before room is made for any of them.
#include "asset/pictures.h"

#include "core/jobs.h"
#include "core/platform.h"

#include <algorithm>
#include <atomic>
#include <new>
#include <optional>
#include <utility>

namespace orrery::pictures {

// The most bytes of full-size pictures that are decoded at once, 1 GiB. It's what one picture of
// sideLimit a side takes, so any picture that can be read fits a group of its own.
constexpr uint64_t groupLimit = uint64_t(sideLimit) * sideLimit * 4;

// The longest name a refusal repeats, in bytes, as a name can be as long as the file it's in.
constexpr size_t nameLimit = 1024;


// The sides a picture of these sides ends up with.
static platform::Sides fit(platform::Sides sides) {
    while (sides.width > pictureLimit || sides.height > pictureLimit) {
        sides = {std::max(sides.width / 2, 1), std::max(sides.height / 2, 1)};
    }

    return sides;
}


// The picture at half the size, each pixel the mean of four, rounded to the nearest. An odd last
// row or column is dropped, and a side of 1 uses its one row or column twice. The mean is of the
// bytes as stored, which darkens fine contrast in a colour a little, but one picture can be a
// colour and a roughness at once, so there's one plain rule.
static Picture halved(const Picture& full) {
    Picture half{std::max(full.width / 2, 1), std::max(full.height / 2, 1), {}};
    half.pixels.resize(size_t(half.width) * half.height * 4);
    size_t row = size_t(full.width) * 4;

    for (int y = 0; y < half.height; y++) {
        const uint8_t* top = full.pixels.data() + row * (size_t(y) * 2);
        const uint8_t* bottom = full.height > 1 ? top + row : top;
        uint8_t* into = half.pixels.data() + size_t(y) * half.width * 4;

        for (int x = 0; x < half.width; x++) {
            size_t left = size_t(x) * 8;
            size_t right = full.width > 1 ? left + 4 : left;

            for (size_t channel = 0; channel < 4; channel++) {
                int upper = top[left + channel] + top[right + channel];
                int lower = bottom[left + channel] + bottom[right + channel];
                into[size_t(x) * 4 + channel] = uint8_t((upper + lower + 2) / 4);
            }
        }
    }

    return half;
}


// A picture's refusal, with its name in the detail.
static Error naming(Error error, const std::string& name) {
    if (name.size() <= nameLimit) {
        error.detail += " The picture is " + name + ".";
    }

    return error;
}


Result<std::vector<Picture>> decode(std::span<const File> files,
                                    uint64_t allowed, // bytes
                                    std::stop_token stop) {
    const Error stopped{"busy", "", "The bake was stopped.", "", ""};

    // What each picture takes at full size, for those before the first that can't be measured.
    std::vector<uint64_t> full;
    std::optional<Error> unmeasured;
    uint64_t bytes = 0;

    for (const File& file : files) {
        if (stop.stop_requested()) {
            return stopped;
        }

        auto sides = platform::measure(file.bytes);
        if (!sides.ok()) {
            unmeasured = naming(sides.error(), file.name);
            break;
        }

        platform::Sides end = fit(sides.value());
        bytes += sizeof(Picture) + uint64_t(end.width) * end.height * 4;
        if (bytes > allowed) {
            const char* detail = "The model's pictures are too large together. Make them smaller.";
            return Error{"range", "", detail, "", ""};
        }

        full.push_back(uint64_t(sides.value().width) * sides.value().height * 4);
    }

    // The pictures before an unmeasured one are still decoded, as one of them may be the first in
    // the list that's wrong.
    std::vector<Picture> made(full.size());
    std::vector<std::optional<Error>> refusals(full.size());
    std::atomic<bool> exhausted = false;

    // In groups, or every core could be holding a full-size picture of its own.
    for (size_t first = 0; first < full.size();) {
        size_t end = first;
        uint64_t held = 0;
        while (end < full.size() && held + full[end] <= groupLimit) {
            held += full[end];
            end++;
        }

        each(end - first, [&](size_t at) {
            if (stop.stop_requested()) {
                return;
            }

            size_t index = first + at;

            // each ends the program if its work throws.
            try {
                auto decoded = platform::decode(files[index].bytes);
                if (!decoded.ok()) {
                    refusals[index] = naming(decoded.error(), files[index].name);
                    return;
                }

                Picture picture = std::move(decoded.value());
                while (picture.width > pictureLimit || picture.height > pictureLimit) {
                    picture = halved(picture);
                }

                made[index] = std::move(picture);
            } catch (const std::bad_alloc&) {
                exhausted = true;
            }
        });

        // A picture passed over is empty, so this comes before any is looked at.
        if (stop.stop_requested()) {
            return stopped;
        }

        if (exhausted) {
            throw std::bad_alloc();
        }

        for (; first < end; first++) {
            if (refusals[first]) {
                return *refusals[first];
            }
        }
    }

    if (unmeasured) {
        return *unmeasured;
    }

    return made;
}

} // namespace orrery::pictures
