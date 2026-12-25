// Compiling shaders and keeping them. No card is opened here, so CI runs it.
#include "render/shader.h"

#include "core/hash.h"
#include "core/platform.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

using orrery::Cache;
using orrery::render::Shaders;

namespace platform = orrery::platform;
namespace disk = std::filesystem;

using Bytes = std::vector<uint8_t>;
using Names = std::vector<std::string>;

namespace {

// A shader that takes its colour from a file it includes.
constexpr const char* tinted = R"(#include "tint.slang"

[shader("pixel")]
float4 pixel() : SV_Target { return tint; }
)";

constexpr const char* red = "static const float4 tint = float4(1, 0, 0, 1);\n";
constexpr const char* green = "static const float4 tint = float4(0, 1, 0, 1);\n";

// The mistake is on the third line.
constexpr const char* broken = R"([shader("pixel")]
float4 pixel() : SV_Target {
    return missing;
}
)";

// A warning on the first line, and the mistake on the third.
constexpr const char* warned = R"(float helper() { int narrow = 1.5; return narrow; }
[shader("pixel")]
float4 pixel() : SV_Target { return missing * helper(); }
)";


// Where the folder of a test's own is. A started program is told only who started it.
disk::path scratch(uint32_t process) {
    auto name = "orrery shader " + std::to_string(process);
    return disk::temp_directory_path() / name;
}


void spill(const disk::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary);
    out << text;
}


// A shaders folder and a cache of the test's own.
struct Scratch {
    disk::path root = scratch(platform::pid());
    disk::path folder = root / "shaders";
    disk::path kept = root / "cache";
    Cache cache{kept};
    Shaders shaders{folder, cache};

    Scratch() {
        disk::remove_all(root);
        disk::create_directories(folder);
    }

    ~Scratch() {
        std::error_code ignored;
        disk::remove_all(root, ignored);
    }

    // Each entry in the cache with the time it was written.
    std::map<std::string, disk::file_time_type> entries() const {
        std::map<std::string, disk::file_time_type> all;
        for (const auto& each : disk::directory_iterator(kept)) {
            all[each.path().filename().string()] = each.last_write_time();
        }

        return all;
    }

    // The name of the one entry whose name starts like this.
    std::string entry(const std::string& start) const {
        Names found;
        for (const auto& [name, time] : entries()) {
            if (name.starts_with(start)) {
                found.push_back(name);
            }
        }

        REQUIRE(found.size() == 1);
        return found[0];
    }
};

} // namespace


// The bytes of a shader that has to compile.
static Bytes compiled(Shaders& shaders, const char* file, const char* entry = "pixel") {
    auto code = shaders.find(file, entry);
    if (!code.ok()) {
        FAIL(code.error().detail);
    }

    return code.value();
}


// A shader's bytes as one short word, for a program to print.
static std::string print(const Bytes& code) {
    auto start = reinterpret_cast<const char*>(code.data());
    return orrery::hex(orrery::fnv({start, code.size()}));
}


// The repository's folder of shaders.
static disk::path ours() {
    auto tests = disk::path(__FILE__).parent_path().parent_path();
    return tests.parent_path() / "shaders";
}


TEST_CASE_FIXTURE(Scratch, "the surface shader compiles") {
    Shaders engine(ours(), cache);

    auto vertex = compiled(engine, "surface.slang", "vertex");
    auto pixel = compiled(engine, "surface.slang", "pixel");

    // DXIL comes in the same container as the older bytecode, which starts with these.
    CHECK(std::string(vertex.begin(), vertex.begin() + 4) == "DXBC");
    CHECK(std::string(pixel.begin(), pixel.begin() + 4) == "DXBC");
    CHECK(vertex != pixel);
}


TEST_CASE_FIXTURE(Scratch, "a shader with a mistake says the file and the line") {
    spill(folder / "broken.slang", broken);

    auto outcome = shaders.find("broken.slang", "pixel");
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "invalid");
    CHECK(outcome.error().path == "broken.slang");
    CAPTURE(outcome.error().detail);
    CHECK(outcome.error().detail.find("broken.slang") != std::string::npos);
    CHECK(outcome.error().detail.find("line 3") != std::string::npos);
}


TEST_CASE_FIXTURE(Scratch, "a warning ahead of a mistake doesn't take the mistake's line") {
    spill(folder / "warned.slang", warned);

    auto outcome = shaders.find("warned.slang", "pixel");
    REQUIRE_FALSE(outcome.ok());
    const auto& detail = outcome.error().detail;
    CAPTURE(detail);
    CHECK(detail.find("warning[") < detail.find("error["));
    CHECK(detail.starts_with("warned.slang, line 3."));
}


TEST_CASE_FIXTURE(Scratch, "a mistake in an included file names that file and its line") {
    spill(folder / "tinted.slang", tinted);
    spill(folder / "tint.slang", "\nstatic const float4 tint = missing;\n");

    auto outcome = shaders.find("tinted.slang", "pixel");
    REQUIRE_FALSE(outcome.ok());
    CAPTURE(outcome.error().detail);
    CHECK(outcome.error().path == "tinted.slang");
    CHECK(outcome.error().detail.find("tint.slang, line 2") != std::string::npos);
}


TEST_CASE_FIXTURE(Scratch, "a shader or an entry point that isn't there is refused") {
    auto missing = shaders.find("gone.slang", "pixel");
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().code == "notFound");
    CHECK(missing.error().path == "gone.slang");
    CHECK(missing.error().detail.find(platform::spell(folder)) != std::string::npos);

    spill(folder / "broken.slang", "");
    auto entry = shaders.find("broken.slang", "pixel");
    REQUIRE_FALSE(entry.ok());
    CHECK(entry.error().code == "invalid");
    CHECK(entry.error().detail.find("pixel") != std::string::npos);
}


TEST_CASE_FIXTURE(Scratch, "a second start compiles nothing") {
    spill(folder / "tinted.slang", tinted);
    spill(folder / "tint.slang", red);
    auto first = compiled(shaders, "tinted.slang");
    auto before = entries();

    Shaders second(folder, cache);
    CHECK(compiled(second, "tinted.slang") == first);
    CHECK(entries() == before);

    // No compiler would make these, so getting them back shows that none ran.
    REQUIRE(cache.keep(entry("shader-"), Bytes{1, 2, 3}).ok());
    Shaders third(folder, cache);
    CHECK(compiled(third, "tinted.slang") == Bytes{1, 2, 3});
}


TEST_CASE_FIXTURE(Scratch, "a changed include gives a new shader and makes its user stale") {
    spill(folder / "tinted.slang", tinted);
    spill(folder / "tint.slang", red);
    auto first = compiled(shaders, "tinted.slang");
    CHECK(shaders.stale() == Names{});

    spill(folder / "tint.slang", green);
    CHECK(shaders.stale() == Names{"tinted.slang"});

    // A second start reads the include too, and doesn't take the red one.
    Shaders second(folder, cache);
    CHECK(compiled(second, "tinted.slang") != first);
    CHECK(compiled(shaders, "tinted.slang") != first);
    CHECK(shaders.stale() == Names{});

    spill(folder / "tint.slang", red);
    auto before = entries();
    CHECK(compiled(shaders, "tinted.slang") == first);
    CHECK(entries() == before);
}


TEST_CASE_FIXTURE(Scratch, "a file saved between its two entry points is still stale") {
    disk::copy_file(ours() / "surface.slang", folder / "surface.slang");
    compiled(shaders, "surface.slang", "vertex");

    std::ofstream(folder / "surface.slang", std::ios::app) << "// saved\n";
    compiled(shaders, "surface.slang", "pixel");

    CHECK(shaders.stale() == Names{"surface.slang"});
}


TEST_CASE_FIXTURE(Scratch, "a shader that fails isn't stale until its file changes") {
    spill(folder / "broken.slang", broken);
    REQUIRE_FALSE(shaders.find("broken.slang", "pixel").ok());
    CHECK(shaders.stale() == Names{});

    spill(folder / "broken.slang", std::string(broken) + "// still broken\n");
    CHECK(shaders.stale() == Names{"broken.slang"});
}


TEST_CASE_FIXTURE(Scratch, "an include that turns up makes a failed shader stale") {
    spill(folder / "tinted.slang", tinted);
    REQUIRE_FALSE(shaders.find("tinted.slang", "pixel").ok());
    CHECK(shaders.stale() == Names{});

    spill(folder / "tint.slang", red);
    CHECK(shaders.stale() == Names{"tinted.slang"});
    compiled(shaders, "tinted.slang");
}


TEST_CASE_FIXTURE(Scratch, "a damaged entry is compiled again") {
    spill(folder / "tinted.slang", tinted);
    spill(folder / "tint.slang", red);
    auto first = compiled(shaders, "tinted.slang");
    auto code = entry("shader-");
    auto list = entry("shaderlist-");

    spill(kept / code, "not what was kept");
    Shaders second(folder, cache);
    CHECK(compiled(second, "tinted.slang") == first);
    CHECK(cache.find(code).ok());

    // Whole as an entry, and no list.
    REQUIRE(cache.keep(list, Bytes{'{', 1}).ok());
    Shaders third(folder, cache);
    CHECK(compiled(third, "tinted.slang") == first);
    CHECK(cache.find(list).value() != Bytes{'{', 1});
}


// A shader that takes its colour from the file named.
static std::string including(const std::string& name) {
    auto rest = std::string(tinted).substr(std::string(tinted).find('\n'));
    return "#include \"" + name + "\"" + rest;
}


// Checks that the shader is refused for what it includes, with the name in the words.
static void refusedFor(Shaders& shaders, const std::string& name) {
    auto outcome = shaders.find("tinted.slang", "pixel");
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "invalid");
    CHECK(outcome.error().path == "tinted.slang");
    CAPTURE(outcome.error().detail);
    CHECK(outcome.error().detail.find(name) != std::string::npos);
    CHECK(outcome.error().detail.find("stay in the shaders folder") != std::string::npos);
}


// The file at the other end is real, so only the refusal can stop it being read.
TEST_CASE_FIXTURE(Scratch, "an include that goes up and out of the folder is refused") {
    spill(root / "outside.slang", red);
    spill(folder / "tinted.slang", including("../outside.slang"));

    refusedFor(shaders, "../outside.slang");

    // It was never remembered as read, so a change to it is nobody's business.
    spill(root / "outside.slang", green);
    CHECK(shaders.stale() == Names{});
}


TEST_CASE_FIXTURE(Scratch, "an include by a full path is refused") {
    spill(root / "outside.slang", red);
    auto full = (root / "outside.slang").generic_string();
    spill(folder / "tinted.slang", including(full));

    refusedFor(shaders, "outside.slang");
}


TEST_CASE_FIXTURE(Scratch, "an include that goes up and stays in the folder works") {
    disk::create_directories(folder / "sub");
    spill(folder / "lights.slang", red);
    spill(folder / "sub" / "a.slang", including("../lights.slang"));

    compiled(shaders, "sub/a.slang");
}


TEST_CASE("a name Windows would read as leading out of the folder isn't inside") {
    const char* out[] = {
        // Up and out, plainly or once Windows has dropped what's on the end.
        "..",
        "../x",
        "..\\x",
        ".. /x",
        "../ /../x",
        ".. ./x",
        "... /x",
        ".../x",
        ". ./x",
        "a/../../x",
        "a/.. /x",
        "../shaders/x",
        // Other names that end in a dot or a space.
        "a./x",
        "a /x",
        "x.",
        "x ",
        // Somewhere else altogether: a drive, a hidden stream or another machine.
        "/x",
        "\\x",
        "//s/x",
        "\\\\s\\x",
        "C:/x",
        "C:x",
        "x::$DATA",
        "a/C:/x",
    };
    for (const char* name : out) {
        CAPTURE(name);
        CHECK_FALSE(orrery::render::inside(name));
    }

    const char* in[] = {"x", "a/x", "a\\x", "./x", "a/../x", "sub/../lights.slang", "a//x", "..x"};
    for (const char* name : in) {
        CAPTURE(name);
        CHECK(orrery::render::inside(name));
    }
}


// A list kept by an engine that read outside names. The key is made without the name, so the shader
// kept for the rest of the list is still found.
TEST_CASE_FIXTURE(Scratch, "an outside name on an old list is never read") {
    spill(root / "outside.slang", red);
    spill(folder / "tinted.slang", tinted);
    spill(folder / "tint.slang", red);
    compiled(shaders, "tinted.slang");

    std::string list = R"(["../outside.slang","tint.slang","tinted.slang"])";
    REQUIRE(cache.keep(entry("shaderlist-"), Bytes(list.begin(), list.end())).ok());
    REQUIRE(cache.keep(entry("shader-"), Bytes{1, 2, 3}).ok());

    Shaders second(folder, cache);
    CHECK(compiled(second, "tinted.slang") == Bytes{1, 2, 3});
}


// Seconds. Only a hang gets this far.
constexpr double patience = 60;


TEST_CASE_FIXTURE(Scratch, "two programs compiling one shader at once both get it") {
    spill(folder / "tinted.slang", tinted);
    spill(folder / "tint.slang", red);

    char* self = nullptr;
    REQUIRE(_get_pgmptr(&self) == 0);
    Names arguments{
        "--no-skip",
        "--no-intro",
        "--test-case=childCompiles",
        std::to_string(platform::pid()),
    };
    auto one = platform::Program::start(self, arguments);
    auto two = platform::Program::start(self, arguments);
    REQUIRE(one.ok());
    REQUIRE(two.ok());

    // Both are up before either is let go, so that they compile together.
    CHECK(one.value().line(patience) == "ready");
    CHECK(two.value().line(patience) == "ready");
    spill(root / "go", "");

    auto first = one.value().line(patience);
    auto second = two.value().line(patience);
    CHECK(one.value().wait(patience) == 0);
    CHECK(two.value().wait(patience) == 0);

    CHECK(first == print(compiled(shaders, "tinted.slang")));
    CHECK(second == first);
}


// What each of those two programs does: waits, compiles, and says what it got.
TEST_CASE("childCompiles" * doctest::skip()) {
    auto root = scratch(static_cast<uint32_t>(std::stoul(__argv[4])));
    std::puts("ready");
    std::fflush(stdout);

    auto deadline = platform::now() + patience;
    while (!disk::exists(root / "go") && platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    Cache cache(root / "cache");
    Shaders shaders(root / "shaders", cache);
    std::puts(print(compiled(shaders, "tinted.slang")).c_str());
    std::fflush(stdout);
    std::_Exit(0);
}
