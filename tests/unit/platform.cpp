#include "core/platform.h"

#include <doctest/doctest.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <process.h>
#include <string>
#include <thread>
#include <vector>

namespace platform = orrery::platform;
namespace files = std::filesystem;

static std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

static void spill(const files::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }

// Windows only calls a file read-only once all three are taken away.
static constexpr auto writable = files::perms::owner_write | files::perms::group_write | files::perms::others_write;

// A fresh folder whose name no single code page can spell.
struct Folder {
    // The process ID keeps two worktrees testing at once out of each other's folder.
    files::path root = files::temp_directory_path() / (files::path(u8"orrery platform 灯 é مصباح ") += std::to_string(platform::pid()));
    files::path from = root / u8"Lámpara.json.tmp", to = root / u8"Lámpara.json";

    Folder() {
        files::remove_all(root);
        files::create_directories(root);
        spill(from, "new");
    }
    ~Folder() {
        std::error_code ignored;
        files::permissions(to, writable, files::perm_options::add, ignored);
        files::remove_all(root, ignored);
    }
};

static void refused(const orrery::Result<orrery::Ok>& outcome, const std::string& code, const files::path& target) {
    REQUIRE_FALSE(outcome.ok());
    auto path = target.u8string();
    CHECK(outcome.error().code == code);
    CHECK(outcome.error().path == std::string(path.begin(), path.end()));
    CHECK_FALSE(outcome.error().detail.empty());
}

TEST_CASE_FIXTURE(Folder, "replacing swaps the new file in, whether or not one was there") {
    REQUIRE(platform::replace(from, to).ok());
    CHECK(slurp(to) == "new");
    CHECK_FALSE(files::exists(from));

    spill(from, "newer");
    REQUIRE(platform::replace(from, to).ok());
    CHECK(slurp(to) == "newer");
    CHECK_FALSE(files::exists(from));
}

TEST_CASE_FIXTURE(Folder, "replacing from a file that isn't there is notFound and the target stays") {
    spill(to, "old");
    files::remove(from);
    refused(platform::replace(from, to), "notFound", to);
    CHECK(slurp(to) == "old");
}

TEST_CASE_FIXTURE(Folder, "replacing a file another program has open is busy and the old one stays") {
    spill(to, "old");
    {
        std::ifstream reader(to);
        refused(platform::replace(from, to), "busy", to);
    }
    CHECK(slurp(to) == "old");
    CHECK(slurp(from) == "new");
}

TEST_CASE_FIXTURE(Folder, "replacing a read-only file is busy and the old one stays") {
    spill(to, "old");
    files::permissions(to, writable, files::perm_options::remove);
    refused(platform::replace(from, to), "busy", to);
    CHECK(slurp(to) == "old");
}

TEST_CASE_FIXTURE(Folder, "replacing into a folder that isn't there is invalid") {
    auto nowhere = root / "gone" / "lamp.json";
    refused(platform::replace(from, nowhere), "invalid", nowhere);
    CHECK(slurp(from) == "new");
}

TEST_CASE("this process is alive, and so is one it isn't allowed to open") {
    CHECK(platform::alive(platform::pid()));
    // 4 is Windows's own System process, and 0 is never a process anyone can open.
    CHECK(platform::alive(4));
    CHECK_FALSE(platform::alive(0));
}

TEST_CASE_FIXTURE(Folder, "a process that ended with exit code 259 isn't alive") {
    auto note = root / "pid.txt";
    // The command is ASCII and PowerShell takes the folder from the environment, as a narrow command line can't spell it.
    REQUIRE(_wputenv_s(L"orreryNote", note.c_str()) == 0);
    // The handle keeps the ended process around, which is when its exit code could be taken for "still running".
    auto child = _spawnlp(_P_NOWAIT, "powershell", "powershell", "-NoProfile", "-Command",
                          "\"Set-Content -LiteralPath $env:orreryNote $PID; exit 259\"", nullptr);
    REQUIRE(child != -1);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    auto waiting = [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        return std::chrono::steady_clock::now() < deadline;
    };
    while (!slurp(note).ends_with('\n') && waiting()) {
    }
    REQUIRE(slurp(note).ends_with('\n'));
    auto pid = static_cast<uint32_t>(std::stoul(slurp(note)));

    while (platform::alive(pid) && waiting()) {
    }
    CHECK_FALSE(platform::alive(pid));

    int status = 0;
    REQUIRE(_cwait(&status, child, 0) == child);
    CHECK(status == 259);
}

TEST_CASE("the working set grows when memory is filled") {
    auto before = platform::memory();
    std::vector<char> block(64 * 1024 * 1024, 1);
    CHECK(platform::memory() > before + 32 * 1024 * 1024);
    CHECK(block.back() == 1);
}

TEST_CASE("the clock counts seconds and only goes forwards") {
    auto first = platform::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    auto passed = platform::now() - first;
    CHECK(passed > 0.09);
    CHECK(passed < 10.0);
}

TEST_CASE_FIXTURE(Folder, "a file more than 260 characters down can be written and replaced") {
    auto deep = root;
    while (deep.native().size() <= 300) deep /= std::string(50, 'a');
    std::error_code failed;
    files::create_directories(deep, failed);
    REQUIRE_FALSE(failed);

    spill(deep / "lamp.tmp", "new");
    REQUIRE(platform::replace(deep / "lamp.tmp", deep / "lamp.json").ok());
    CHECK(slurp(deep / "lamp.json") == "new");
}

TEST_CASE_FIXTURE(Folder, "a path that isn't valid Unicode is spelled with a replacement character") {
    // Half of a surrogate pair, which Windows allows in a name.
    auto target = root / L"odd\xD800.json";
    files::remove(from);
    auto outcome = platform::replace(from, target);
    REQUIRE_FALSE(outcome.ok());
    CHECK(outcome.error().code == "notFound");
    auto folder = root.u8string();
    CHECK(outcome.error().path == std::string(folder.begin(), folder.end()) + "\\odd\xEF\xBF\xBD.json");
}

TEST_CASE("random bytes differ from one call to the next") {
    std::array<uint8_t, 16> first{}, second{};
    REQUIRE(platform::random(first).ok());
    REQUIRE(platform::random(second).ok());
    CHECK(first != second);
}

TEST_CASE_FIXTURE(Folder, "a locked file can't be locked again until the lock is let go") {
    auto file = root / u8"lás";
    {
        auto held = platform::lock(file);
        REQUIRE(held.ok());
        auto again = platform::lock(file);
        REQUIRE_FALSE(again.ok());
        CHECK(again.error().code == "busy");
    }
    CHECK(platform::lock(file).ok());
}

TEST_CASE_FIXTURE(Folder, "a lock in a folder that isn't there is invalid") {
    auto held = platform::lock(root / "gone" / "lock");
    REQUIRE_FALSE(held.ok());
    CHECK(held.error().code == "invalid");
}
