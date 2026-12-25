#include "asset/cache.h"

#include "core/platform.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <latch>
#include <new>
#include <string>
#include <thread>
#include <vector>

using orrery::Cache;
using orrery::key;

namespace platform = orrery::platform;
namespace disk = std::filesystem;

using Bytes = std::vector<uint8_t>;

// What this thread has asked operator new for, in bytes, since the program began.
static thread_local size_t asked = 0;


// Replaced for every test in this program, so that one can see whether keep takes room for a copy.
void* operator new(size_t size) {
    asked += size;

    void* room = std::malloc(size > 0 ? size : 1);
    if (!room) {
        throw std::bad_alloc{};
    }

    return room;
}


void operator delete(void* room) noexcept { std::free(room); }


void operator delete(void* room, size_t) noexcept { std::free(room); }


namespace {

// A folder of the test's own, with the cache one level down so that a key that climbed out of it
// would be seen.
struct Scratch {
    // The process ID keeps two worktrees testing at once out of each other's folder.
    std::string process = std::to_string(platform::pid());
    disk::path root = disk::temp_directory_path() / ("orrery cache " + process);
    disk::path folder = root / "cache";
    Cache cache{folder};

    Scratch() {
        disk::remove_all(root);
        disk::create_directories(root);
    }

    ~Scratch() {
        std::error_code ignored;
        disk::remove_all(root, ignored);
    }

    // Every file under the test's folder, temporary ones included.
    int count() const {
        int files = 0;
        for (const auto& entry : disk::recursive_directory_iterator(root)) {
            if (entry.is_regular_file()) {
                files++;
            }
        }

        return files;
    }
};

} // namespace


static void spill(const disk::path& file, const Bytes& bytes) {
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
}


static Bytes slurp(const disk::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}


static bool found(const Cache& cache, std::string_view name, const Bytes& bytes) {
    auto held = cache.find(name);
    return held.ok() && held.value() == bytes;
}


TEST_CASE_FIXTURE(Scratch, "what is kept is found") {
    Bytes bytes{1, 2, 0, 255};

    // Making a cache touches nothing on disk.
    CHECK_FALSE(disk::exists(folder));

    auto missing = cache.find("lamp");
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().code == "notFound");
    CHECK(missing.error().path == "lamp");
    CHECK_FALSE(missing.error().detail.empty());

    REQUIRE(cache.keep("lamp", bytes).ok());
    CHECK(found(cache, "lamp", bytes));
    CHECK(found(Cache(folder), "lamp", bytes));
    CHECK(count() == 1);
}


// Every cache already on a machine is laid out like this, so a change here strands them all.
TEST_CASE_FIXTURE(Scratch, "an entry's file is its bytes and then their fnv, little end first") {
    Bytes bytes{1, 2, 0, 255};
    Bytes file{1, 2, 0, 255, 147, 198, 104, 81, 119, 3, 126, 190};
    REQUIRE(cache.keep("lamp", bytes).ok());

    CHECK(slurp(folder / "lamp") == file);

    // Put there by hand, as an earlier build would have left it.
    spill(folder / "older", file);
    CHECK(found(cache, "older", bytes));
}


// Two and a half of the pieces an entry is compared in. No piece is like another, and bytes over
// 127 are among them.
static Bytes several() {
    Bytes bytes(5 * 1024 * 1024 / 2);
    for (size_t at = 0; at < bytes.size(); at++) {
        bytes[at] = uint8_t(at % 251);
    }

    return bytes;
}


TEST_CASE_FIXTURE(Scratch, "an entry that differs from the bytes in any piece is replaced") {
    Bytes bytes = several();
    REQUIRE(cache.keep("lamp", bytes).ok());
    Bytes whole = slurp(folder / "lamp");

    // In the first piece, in the last one, and at both ends of the ending.
    for (size_t at : {size_t(0), bytes.size() - 1, bytes.size(), whole.size() - 1}) {
        CAPTURE(at);
        Bytes damaged = whole;
        damaged[at] ^= 1;
        spill(folder / "lamp", damaged);

        REQUIRE(cache.keep("lamp", bytes).ok());
        CHECK((slurp(folder / "lamp") == whole));
    }

    Bytes longer = whole;
    longer.push_back(0);
    Bytes shorter = whole;
    shorter.pop_back();

    for (const Bytes& wrong : {longer, shorter}) {
        CAPTURE(wrong.size());
        spill(folder / "lamp", wrong);

        REQUIRE(cache.keep("lamp", bytes).ok());
        CHECK((slurp(folder / "lamp") == whole));
    }
}


// A wrong "no" would try to replace the entry, which the reader makes busy.
TEST_CASE_FIXTURE(Scratch, "keeping the same bytes in several pieces leaves the entry alone") {
    Bytes bytes = several();
    REQUIRE(cache.keep("lamp", bytes).ok());

    std::ifstream reader(folder / "lamp", std::ios::binary);
    REQUIRE(reader.is_open());

    CHECK(cache.keep("lamp", bytes).ok());
}


TEST_CASE_FIXTURE(Scratch, "keeping bytes never takes room for a copy of them") {
    // Far more than anything keep needs room for besides the bytes.
    constexpr size_t large = 8 * 1024 * 1024;
    Bytes bytes(large, 1);
    Bytes others(large, 2);

    // Nothing there yet, then the same bytes there, then other bytes of the same length.
    for (const Bytes* kept : {&bytes, &bytes, &others}) {
        size_t before = asked;
        auto outcome = cache.keep("lamp", *kept);
        size_t taken = asked - before;

        REQUIRE(outcome.ok());
        CHECK(taken < large / 2);
    }
}


TEST_CASE_FIXTURE(Scratch, "an entry whose bytes were damaged isn't found") {
    Bytes bytes{1, 2, 3, 4};
    REQUIRE(cache.keep("lamp", bytes).ok());

    std::fstream file(folder / "lamp", std::ios::binary | std::ios::in | std::ios::out);
    file.put(9);
    file.close();

    auto damaged = cache.find("lamp");
    REQUIRE_FALSE(damaged.ok());
    CHECK(damaged.error().code == "notFound");

    REQUIRE(cache.keep("lamp", bytes).ok());
    CHECK(found(cache, "lamp", bytes));
}


TEST_CASE_FIXTURE(Scratch, "an entry of no bytes is kept and found") {
    REQUIRE(cache.keep("nothing", {}).ok());
    CHECK(found(cache, "nothing", {}));
}


TEST_CASE_FIXTURE(Scratch, "a file too short to be an entry isn't found") {
    disk::create_directories(folder);
    spill(folder / "lamp", {1, 2, 3});

    auto outcome = cache.find("lamp");
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "notFound");
}


TEST_CASE_FIXTURE(Scratch, "two writers keeping one key at once leave one whole entry") {
    constexpr int writers = 16;
    Cache other(folder);

    // Each thread's bytes are its own, and large enough that the writes overlap.
    std::vector<Bytes> bodies;
    for (int index = 0; index < writers; index++) {
        bodies.emplace_back(size_t(1 << 20), uint8_t(index));
    }

    std::array<std::string, writers> codes;
    std::latch start(writers);
    std::vector<std::thread> threads;

    for (int index = 0; index < writers; index++) {
        threads.emplace_back([&, index] {
            Cache& mine = index % 2 == 0 ? cache : other;
            start.arrive_and_wait();

            auto kept = mine.keep("lamp", bodies[index]);
            if (!kept.ok()) {
                codes[index] = kept.error().code;
            }
        });
    }

    for (auto& thread : threads) {
        thread.join();
    }

    for (const auto& code : codes) {
        CHECK((code.empty() || code == "busy"));
    }
    CHECK(std::ranges::count(codes, "") >= 1);

    auto held = cache.find("lamp");
    REQUIRE(held.ok());
    CHECK(std::ranges::count(bodies, held.value()) == 1);
    CHECK(count() == 1);
}


TEST_CASE_FIXTURE(Scratch, "a writer killed partway leaves nothing to find") {
    Bytes bytes{1, 2, 3, 4};
    disk::create_directories(folder);
    spill(folder / "lamp.999.0.tmp", {1, 2});

    auto outcome = cache.find("lamp");
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "notFound");

    REQUIRE(cache.keep("lamp", bytes).ok());
    CHECK(found(cache, "lamp", bytes));
}


TEST_CASE("the same source gives the same key and one changed byte gives another") {
    Bytes source{1, 2, 3};
    Bytes changed{1, 2, 4};

    CHECK(key("model", "1", source) == key("model", "1", source));
    CHECK(key("model", "1", source) != key("model", "1", changed));

    // Nothing hashed is FNV's published starting value.
    CHECK(key("model", "1", {}) == "model-1-0-cbf29ce484222325");
}


TEST_CASE("kinds and versions that only look alike get different keys") {
    CHECK(key("shader", "v", {}) != key("shader", "V", {}));
    CHECK(key("a-b", "c", {}) != key("a", "b-c", {}));
}


TEST_CASE_FIXTURE(Scratch, "a version that reads as a path stays inside the cache's folder") {
    Bytes bytes{1};
    std::string name = key("model", "../x:\\y", {});

    CHECK(name.find_first_of("/\\:.") == std::string::npos);

    REQUIRE(cache.keep(name, bytes).ok());
    CHECK(found(cache, name, bytes));
    CHECK(disk::is_regular_file(folder / name));
    CHECK(count() == 1);
}


TEST_CASE_FIXTURE(Scratch, "a key that key would never write is refused") {
    for (std::string_view name : {"../x", "", "a.b", "A", "a\\b", "c:x", "\xff"}) {
        CAPTURE(name);

        auto looked = cache.find(name);
        REQUIRE_FALSE(looked.ok());
        CHECK(looked.error().code == "invalid");

        auto kept = cache.keep(name, Bytes{1});
        REQUIRE_FALSE(kept.ok());
        CHECK(kept.error().code == "invalid");
    }

    CHECK(count() == 0);
}


// The least time a busy file is tried for. Only the lower bound is checked, as a slow machine
// can only make the wait longer.
constexpr double patience = 0.05;


TEST_CASE_FIXTURE(Scratch, "a reader holding an entry makes keeping other bytes busy") {
    Bytes old{1, 2, 3};
    Bytes fresh{4, 5, 6};
    REQUIRE(cache.keep("lamp", old).ok());

    {
        std::ifstream reader(folder / "lamp", std::ios::binary);
        REQUIRE(reader.is_open());

        double start = platform::now();
        auto kept = cache.keep("lamp", fresh);
        CHECK(platform::now() - start >= patience);

        REQUIRE_FALSE(kept.ok());
        CHECK(kept.error().code == "busy");
        CHECK(kept.error().path == "lamp");
        CHECK_FALSE(kept.error().detail.empty());
        CHECK(found(cache, "lamp", old));
        CHECK(count() == 1);
    }

    REQUIRE(cache.keep("lamp", fresh).ok());
    CHECK(found(cache, "lamp", fresh));
}


TEST_CASE_FIXTURE(Scratch, "keeping the same bytes while a reader holds them is fine") {
    Bytes bytes{1, 2, 3};
    REQUIRE(cache.keep("lamp", bytes).ok());

    std::ifstream reader(folder / "lamp", std::ios::binary);
    REQUIRE(reader.is_open());

    CHECK(cache.keep("lamp", bytes).ok());
}


TEST_CASE_FIXTURE(Scratch, "an entry nobody can open is busy and not missing") {
    REQUIRE(cache.keep("lamp", Bytes{1}).ok());

    auto lock = platform::lock(folder / "lamp");
    REQUIRE(lock.ok());

    double start = platform::now();
    auto outcome = cache.find("lamp");
    CHECK(platform::now() - start >= patience);

    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "busy");
    CHECK(outcome.error().path == "lamp");
}


TEST_CASE_FIXTURE(Scratch, "a reader during swaps only ever sees a whole entry") {
    constexpr int swapsWanted = 200;
    const std::array<Bytes, 2> bodies{Bytes(100000, 1), Bytes(50000, 2)};
    REQUIRE(cache.keep("lamp", bodies[0]).ok());

    std::atomic<bool> done = false;
    std::atomic<int> reads = 0;
    std::vector<std::string> faults;

    std::thread reader([&] {
        Cache mine(folder);
        while (!done) {
            auto held = mine.find("lamp");
            if (!held.ok() && held.error().code != "busy") {
                faults.push_back(held.error().code);
            }
            if (held.ok() && held.value() != bodies[0] && held.value() != bodies[1]) {
                faults.push_back("part of an entry");
            }
            reads++;
        }
    });

    while (reads == 0) {
        std::this_thread::yield();
    }

    // Counted in swaps that happened, as the reader can hold the entry past a keep's patience.
    std::string refused;
    for (int swaps = 0; swaps < swapsWanted && refused.empty();) {
        auto kept = cache.keep("lamp", bodies[(swaps + 1) % 2]);
        if (kept.ok()) {
            swaps++;
        } else if (kept.error().code != "busy") {
            refused = kept.error().code;
        }
    }

    done = true;
    reader.join();

    CHECK(refused == "");
    CHECK(faults == std::vector<std::string>{});
}
