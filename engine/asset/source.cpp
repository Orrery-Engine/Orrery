// Reading a model's own file, and the files it names, into memory. A model can come from anywhere,
// so a name in it is judged as text, then looked for on the disk, and only then opened.
#include "asset/source.h"

#include <fastgltf/uri.hpp>
#include <simdjson.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <system_error>

namespace orrery {

namespace disk = std::filesystem;

// The most bytes of a name as the model writes it. Undoing its percents takes time with the square
// of its length, and no exporter writes a name anywhere near this.
constexpr size_t nameLimit = 1024;

// The bytes each file's length takes after the files.
constexpr size_t lengthBytes = sizeof(uint64_t);


namespace {

// A file that's been looked at and not yet opened.
struct Found {
    disk::path file;
    uint64_t size = 0;
};

} // namespace


// The error for more bytes than the limit.
static Error over() {
    const char* detail = "The model's files come to over 1 GiB. Split it or simplify it.";
    return {"range", "", detail, "", ""};
}


// Whether something is an ordinary file, and how big, without opening it.
static Result<Found> measure(const disk::path& file) {
    std::error_code failed;
    auto type = disk::symlink_status(file, failed).type();

    if (type == disk::file_type::not_found) {
        return Error{"notFound", "", "There's no file there.", "", ""};
    }

    if (type == disk::file_type::symlink || type == disk::file_type::junction) {
        return Error{"invalid", "", "This is a link. Put the file itself there.", "", ""};
    }

    Error unreadable{"busy", "", "The file couldn't be read. Close whatever has it open.", "", ""};
    if (type == disk::file_type::none && failed != std::errc::invalid_argument) {
        return unreadable;
    }

    // NUL has no type to give, and Windows says the question itself was wrong.
    if (type != disk::file_type::regular || failed == std::errc::invalid_argument) {
        return Error{"invalid", "", "This isn't an ordinary file.", "", ""};
    }

    uint64_t size = disk::file_size(file, failed);
    if (failed) {
        return unreadable;
    }

    return Found{file, size};
}


// Fills all of a place from the start of a file, or says it couldn't.
static bool load(const disk::path& file, std::span<std::byte> into) {
    std::ifstream in(file, std::ios::binary);
    auto start = reinterpret_cast<char*>(into.data());

    return in && in.read(start, std::streamsize(into.size()));
}


// A . is the only part that may end in a dot, which takes in .. as well. Windows drops a dot or a
// space from the end of a name, so either would be read as another name than the one judged.
bool inside(std::string_view name) {
    // Making a path from bytes that aren't UTF-8 throws.
    if (!simdjson::validate_utf8(name.data(), name.size())) {
        return false;
    }

    // A colon is a drive, an address or a hidden stream.
    auto barred = [](char letter) {
        std::string_view marks = ":\\\"<>|?*";
        return static_cast<unsigned char>(letter) < 32 || marks.find(letter) != marks.npos;
    };
    if (std::ranges::any_of(name, barred)) {
        return false;
    }

    // An empty part is a slash at the start or the end, or two together.
    size_t start = 0;
    while (start <= name.size()) {
        size_t end = std::min(name.find('/', start), name.size());
        std::string_view part = name.substr(start, end - start);

        if (part.empty()) {
            return false;
        }

        if (part != "." && (part.ends_with('.') || part.ends_with(' '))) {
            return false;
        }

        start = end + 1;
    }

    return true;
}


// The file a name leads to, going down from the model's folder one part at a time so that no link
// is gone through.
static Result<Found> follow(const disk::path& folder, const std::string& written) {
    Error outside{"invalid", "", "A name has to stay in the model's folder.", "", ""};
    if (written.size() > nameLimit) {
        const char* detail = "The model names a file by a name too long to read. Shorten it.";
        return Error{"invalid", "", detail, "", ""};
    }

    // Judged after the percents are undone, as %2e%2e%2f is ../ and only shows it then.
    std::string name = fastgltf::decodePercents(written);
    if (!inside(name)) {
        return outside;
    }

    disk::path place = folder;
    size_t start = 0;
    size_t end = 0;

    while (end < name.size()) {
        end = std::min(name.find('/', start), name.size());
        std::u8string part(name.begin() + start, name.begin() + end);
        start = end + 1;

        if (part == u8".") {
            continue;
        }

        place /= part;

        std::error_code failed;
        auto type = disk::symlink_status(place, failed).type();
        if (type == disk::file_type::symlink || type == disk::file_type::junction) {
            return Error{"invalid", "", "A name goes through a link.", "", ""};
        }

        // What's last is looked at by measure.
        if (end < name.size() && type != disk::file_type::directory) {
            return Error{"notFound", "", "There's no folder there.", "", ""};
        }
    }

    auto found = measure(place);
    if (!found.ok()) {
        return found;
    }

    // A second name for a file can be anywhere on the drive, and nothing about this one shows it.
    std::error_code failed;
    uint64_t names = disk::hard_link_count(place, failed);
    if (failed) {
        return Error{"busy", "", "The file couldn't be read. Close whatever has it open.", "", ""};
    }

    if (names > 1) {
        return Error{"invalid", "", "This file has a second name. Put a copy there.", "", ""};
    }

    return found;
}


// The bytes of the model's own file.
Result<Bytes> read(const disk::path& file) {
    auto found = measure(file);
    if (!found.ok()) {
        return found.error();
    }

    uint64_t size = found.value().size;
    if (size > sourceLimit) {
        return over();
    }

    Bytes bytes;
    bytes.reserve(size + lengthBytes);
    bytes.resize(size);
    if (!load(file, bytes)) {
        return Error{"busy", "", "The file couldn't be read. Close whatever has it open.", "", ""};
    }

    return bytes;
}


// Finds every named file and adds up their sizes, then makes room once and reads them.
Result<Spans> gather(const disk::path& folder, Names names, Bytes& bytes) {
    std::vector<Found> files;
    uint64_t total = bytes.size();

    // A name past the limit is left out, as it can be as long as the whole file.
    auto naming = [](Error error, const std::string& name) {
        if (name.size() <= nameLimit) {
            error.detail += " The model names " + name + ".";
        }

        return error;
    };

    for (const std::string& name : names) {
        auto found = follow(folder, name);
        if (!found.ok()) {
            return naming(found.error(), name);
        }

        total += found.value().size;
        if (total > sourceLimit) {
            return naming(over(), name);
        }

        files.push_back(found.value());
    }

    std::vector<uint64_t> lengths{bytes.size()};

    // Room for the lengths too, so that nothing moves once a span points into the list.
    bytes.reserve(total + lengthBytes * (files.size() + 1));
    bytes.resize(total);

    Spans spans;
    size_t at = lengths.front();

    for (size_t file = 0; file < files.size(); file++) {
        auto place = std::span(bytes).subspan(at, files[file].size);
        if (!load(files[file].file, place)) {
            Error held{"busy", "", "A file couldn't be read. Close whatever has it open.", "", ""};
            return naming(held, names[file]);
        }

        spans.push_back(place);
        lengths.push_back(place.size());
        at += place.size();
    }

    for (uint64_t length : lengths) {
        std::byte eight[lengthBytes];
        std::memcpy(eight, &length, lengthBytes);
        bytes.insert(bytes.end(), eight, eight + lengthBytes);
    }

    return spans;
}

} // namespace orrery
