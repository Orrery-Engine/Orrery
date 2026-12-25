// The cache every workspace on this machine shares: a file for each key, holding the bytes kept and
// then their fnv, so that a damaged or half-written file isn't taken for a whole one.
#include "asset/cache.h"

#include "core/hash.h"
#include "core/platform.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <format>
#include <fstream>
#include <system_error>
#include <thread>

namespace orrery {

namespace disk = std::filesystem;

// How long a busy file is tried again for, in seconds. The same wait as the project's files get.
constexpr double patience = 0.05;

// Bytes of an entry read at a time when it's compared, small beside any entry worth sparing.
constexpr size_t pieceBytes = 1024 * 1024;

// What every entry ends in: the fnv of the bytes before it, little end first as it lies in memory.
using Ending = std::array<uint8_t, sizeof(uint64_t)>;


// The bytes as the text that fnv takes.
static std::string_view text(std::span<const uint8_t> bytes) {
    auto start = reinterpret_cast<const char*>(bytes.data());
    return {start, bytes.size()};
}


// The ending an entry holding these bytes has.
static Ending ending(std::span<const uint8_t> bytes) {
    uint64_t sum = fnv(text(bytes));
    return std::bit_cast<Ending>(sum);
}


// Whether a key holds this character as it is. No capitals, as Windows takes A and a for one name.
static bool plain(char character) {
    bool letter = character >= 'a' && character <= 'z';
    bool digit = character >= '0' && character <= '9';
    return letter || digit;
}


// A kind or a version with every other byte written as % and two hex digits, the % included. That
// leaves no slash, colon or dot, and no two texts that come out alike.
static std::string escaped(std::string_view part) {
    std::string safe;

    for (char character : part) {
        if (plain(character)) {
            safe += character;
        } else {
            safe += std::format("%{:02x}", static_cast<unsigned char>(character));
        }
    }

    return safe;
}


// Refuses a key with anything in it that key() never writes, as it could name a file elsewhere.
static Result<Ok> check(std::string_view key) {
    auto written = [](char character) {
        bool mark = character == '%' || character == '-';
        return mark || plain(character);
    };

    if (key.empty() || !std::ranges::all_of(key, written)) {
        return Error{"invalid", "", "That isn't a cache key. Make one with key().", "", ""};
    }

    return Ok{};
}


static Error refusal(const char* code, const disk::path& entry, const char* detail) {
    return {code, platform::spell(entry.filename()), detail, "", ""};
}


// Makes an attempt again while it's refused as busy. The last try begins after patience has run
// out, so a refusal means the file was still held then, however long this thread was put aside.
template <class Attempt> static auto patiently(const Attempt& attempt) {
    auto deadline = platform::now() + patience;

    while (true) {
        // Read before the try. Read after it, a file let go in between would be refused without
        // another look.
        bool late = platform::now() >= deadline;

        auto outcome = attempt();
        if (outcome.ok() || outcome.error().code != "busy" || late) {
            return outcome;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}


// Why an entry's file couldn't be read: notFound when there isn't one, and busy when there is.
static Error unread(const disk::path& entry) {
    std::error_code failed;
    if (disk::status(entry, failed).type() == disk::file_type::not_found) {
        return refusal("notFound", entry, "Nothing is kept under this key. Keep it first.");
    }

    return refusal("busy", entry, "The entry couldn't be opened. Close what has it open.");
}


// The whole of an entry's file, ending and all. notFound at once when there isn't one.
static Result<std::vector<uint8_t>> load(const disk::path& entry) {
    return patiently([&]() -> Result<std::vector<uint8_t>> {
        std::ifstream in(entry, std::ios::binary | std::ios::ate);
        if (in) {
            std::vector<uint8_t> whole(static_cast<size_t>(in.tellg()));

            in.seekg(0);
            in.read(reinterpret_cast<char*>(whole.data()), std::streamsize(whole.size()));
            if (in) {
                return whole;
            }
        }

        return unread(entry);
    });
}


// Whether the stream's next bytes are these, read a piece at a time. A read that fails says no and
// leaves the stream failed.
static bool follows(std::istream& in, std::span<const uint8_t> bytes) {
    std::vector<char> piece(std::min(bytes.size(), pieceBytes));

    while (!bytes.empty()) {
        size_t size = std::min(bytes.size(), piece.size());
        in.read(piece.data(), std::streamsize(size));
        if (!in || std::string_view(piece.data(), size) != text(bytes.first(size))) {
            return false;
        }

        bytes = bytes.subspan(size);
    }

    return true;
}


// Whether the entry's file is there and holds exactly these bytes and then this ending. The file
// isn't loaded, as an entry can be as big as a model and the model is already in memory twice.
static bool holds(const disk::path& entry, std::span<const uint8_t> bytes, const Ending& end) {
    auto same = patiently([&]() -> Result<bool> {
        std::ifstream in(entry, std::ios::binary | std::ios::ate);
        if (in) {
            if (static_cast<size_t>(in.tellg()) != bytes.size() + end.size()) {
                return false;
            }

            in.seekg(0);
            bool alike = follows(in, bytes) && follows(in, end);
            if (in) {
                return alike;
            }
        }

        return unread(entry);
    });

    return same.ok() && same.value();
}


Cache::Cache(disk::path folder) : folder(std::move(folder)) {}


// The bytes kept under a key, without their ending.
Result<std::vector<uint8_t>> Cache::find(std::string_view key) const {
    auto usable = check(key);
    if (!usable.ok()) {
        return usable.error();
    }

    auto entry = folder / key;
    auto held = load(entry);
    if (!held.ok()) {
        return held.error();
    }

    auto& bytes = held.value();
    if (bytes.size() >= sizeof(Ending)) {
        auto body = std::span(bytes).first(bytes.size() - sizeof(Ending));

        if (std::ranges::equal(ending(body), std::span(bytes).last(sizeof(Ending)))) {
            bytes.resize(body.size());
            return std::move(bytes);
        }
    }

    return refusal("notFound", entry, "The entry is damaged. Make it again and keep it.");
}


// Writes an entry beside its place and swaps it in, so that a reader finds all of it or none.
// Windows won't replace a file that's open, so the swap is tried again while a reader has it.
Result<Ok> Cache::keep(std::string_view key, std::span<const uint8_t> bytes) {
    auto usable = check(key);
    if (!usable.ok()) {
        return usable.error();
    }

    auto entry = folder / key;
    auto end = ending(bytes);

    if (holds(entry, bytes, end)) {
        return Ok{};
    }

    std::error_code failed;
    disk::create_directories(folder, failed);
    if (failed) {
        return refusal("invalid", entry, "The cache's folder can't be made. Is a file in the way?");
    }

    // The process ID keeps two programs apart, and the number two threads of one program.
    static std::atomic<uint64_t> written = 0;
    auto temporary = entry;
    temporary += std::format(".{}.{}.tmp", platform::pid(), written++);

    // It refuses a link or a second name put there, which a stream would have written through.
    auto stored = platform::overwrite(temporary, text(bytes), text(end));
    if (!stored.ok()) {
        disk::remove(temporary, failed);
        auto error = stored.error();
        error.path = platform::spell(entry.filename());
        return error;
    }

    auto swapped = patiently([&] { return platform::replace(temporary, entry); });
    if (swapped.ok()) {
        return Ok{};
    }

    disk::remove(temporary, failed);

    // Somebody else may have kept the same bytes first, which is as good.
    if (swapped.error().code == "busy" && holds(entry, bytes, end)) {
        return Ok{};
    }

    auto error = swapped.error();
    error.path = platform::spell(entry.filename());
    return error;
}


// The kind, the version, the source's length and its fnv.
std::string key(std::string_view kind, std::string_view version, std::span<const uint8_t> source) {
    uint64_t sum = fnv(text(source));
    return std::format("{}-{}-{}-{}", escaped(kind), escaped(version), source.size(), hex(sum));
}

} // namespace orrery
