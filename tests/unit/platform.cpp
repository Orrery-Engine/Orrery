// What the engine asks Windows for, asked of the real Windows.
#include "core/platform.h"

#include <doctest/doctest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <process.h>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace platform = orrery::platform;
namespace files = std::filesystem;

// The longest a test waits to be told something. Far more than it takes, for a machine that's busy building.
constexpr std::chrono::seconds patience{10};

// How long a test gives a second call that shouldn't come, or a tell that's still running.
constexpr std::chrono::milliseconds pause{300};

// Times a watcher is opened and closed under writes, to meet a read at as many points as it can.
constexpr int closings = 200;

// Files made while tell is held up. Each is told at least twice with a name of 200 units, so about 400 bytes a time, which
// is several times what one 64 KB read holds.
constexpr int flood = 400;

static std::string slurp(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

static void spill(const files::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }

// Windows only calls a file read-only once all three are taken away.
static constexpr auto writable = files::perms::owner_write | files::perms::group_write | files::perms::others_write;

static std::u8string number(uint32_t value) {
    auto digits = std::to_string(value);
    return {digits.begin(), digits.end()};
}

// A fresh folder whose name no single code page can spell.
struct Folder {
    // Named for the process, so that tests running from another worktree don't delete it from under a watcher.
    files::path root = files::temp_directory_path() / (u8"orrery platform 灯 é مصباح " + number(platform::pid()));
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

// Waits for a flag that another thread sets, and gives up rather than hang.
static bool raised(const std::atomic<bool>& flag) {
    auto deadline = std::chrono::steady_clock::now() + patience;
    while (!flag && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
    return flag;
}

// What a watcher has told so far, for a test to wait on.
struct Heard {
    std::mutex guard;
    std::condition_variable more;
    std::set<files::path> paths;
    int losses = 0;

    platform::Watcher::Tell tell() {
        return [this](std::vector<files::path> changed, bool lost) {
            std::lock_guard lock(guard);
            paths.insert(changed.begin(), changed.end());
            losses += lost ? 1 : 0;
            more.notify_all();
        };
    }

    bool path(const files::path& wanted) {
        std::unique_lock lock(guard);
        return more.wait_for(lock, patience, [&] { return paths.contains(wanted); });
    }

    bool has(const files::path& wanted) {
        std::lock_guard lock(guard);
        return paths.contains(wanted);
    }

    void forget() {
        std::lock_guard lock(guard);
        paths.clear();
    }

    bool lost() {
        std::unique_lock lock(guard);
        return more.wait_for(lock, patience, [&] { return losses > 0; });
    }
};

static std::unique_ptr<platform::Watcher> watch(const files::path& root, platform::Watcher::Tell tell) {
    auto opened = platform::Watcher::open(root, std::move(tell));
    REQUIRE(opened.ok());
    return std::move(opened.value());
}

TEST_CASE_FIXTURE(Folder, "a file written under a watched folder is told by its path from that folder") {
    files::create_directories(root / u8"scènes");
    Heard heard;
    auto watcher = watch(root, heard.tell());

    spill(root / u8"scènes" / u8"灯.json", "new");
    CHECK(heard.path(files::path(u8"scènes") / u8"灯.json"));
}

TEST_CASE_FIXTURE(Folder, "renaming a file tells both its names") {
    Heard heard;
    auto watcher = watch(root, heard.tell());

    files::rename(from, to);
    CHECK(heard.path(from.filename()));
    CHECK(heard.path(to.filename()));
}

TEST_CASE_FIXTURE(Folder, "a folder that's added, renamed or removed is told") {
    Heard heard;
    auto watcher = watch(root, heard.tell());

    files::create_directory(root / "objects");
    CHECK(heard.path("objects"));

    files::rename(root / "objects", root / "binned");
    CHECK(heard.path("binned"));

    heard.forget();
    files::remove(root / "binned");
    CHECK(heard.path("binned"));
}

TEST_CASE_FIXTURE(Folder, "a folder whose own write time changed isn't told") {
    auto file = root / "objects" / "lamp.json";
    files::create_directory(root / "objects");
    spill(file, "old");
    // Windows doesn't tell of a write time that has hardly moved, so let the folder's age.
    std::this_thread::sleep_for(pause);
    Heard heard;
    auto watcher = watch(root, heard.tell());

    // Saved as the hub saves, which moves the folder's write time.
    spill(root / "objects" / "lamp.json.tmp", "new");
    REQUIRE(platform::replace(root / "objects" / "lamp.json.tmp", file).ok());
    REQUIRE(heard.path(files::path("objects") / "lamp.json"));
    // Windows can tell of the folder after what's written later, so there's no file to wait for instead.
    std::this_thread::sleep_for(pause);
    CHECK_FALSE(heard.has("objects"));
}

TEST_CASE_FIXTURE(Folder, "a change made through a short name is told by the long one") {
    auto file = root / "a long lamp name.json";
    auto brief = root / "ALONGL~1.JSO";
    spill(file, "old");
    if (!files::exists(brief)) {
        MESSAGE("this drive makes no short names, so there is nothing to try");
        return;
    }
    Heard heard;
    auto watcher = watch(root, heard.tell());

    spill(brief, "newer");
    CHECK(heard.path(file.filename()));
    CHECK_FALSE(heard.has(brief.filename()));
}

TEST_CASE_FIXTURE(Folder, "more changes than one read holds are told as lost, and watching goes on") {
    Heard heard;
    std::atomic<bool> entered = false, held = true;
    auto pass = heard.tell();
    auto watcher = watch(root, [&](std::vector<files::path> changed, bool lost) {
        entered = true;
        while (held) std::this_thread::yield();
        pass(std::move(changed), lost);
    });

    spill(root / "first.json", "new");
    REQUIRE(raised(entered));
    for (int each = 0; each < flood; each++) spill(root / (std::to_string(each) + std::string(200, 'a')), "new");
    held = false;
    CHECK(heard.lost());

    spill(root / "after.json", "new");
    CHECK(heard.path("after.json"));
}

TEST_CASE_FIXTURE(Folder, "a watched folder that's deleted is told as lost, once") {
    Heard heard;
    auto watcher = watch(root, heard.tell());

    CHECK(watcher->listening());
    files::remove_all(root);
    REQUIRE(heard.lost());
    CHECK_FALSE(watcher->listening());
    std::this_thread::sleep_for(pause);
    std::lock_guard lock(heard.guard);
    CHECK(heard.losses == 1);
}

TEST_CASE_FIXTURE(Folder, "a watcher goes on after the thread that opened it has ended") {
    Heard heard;
    std::unique_ptr<platform::Watcher> watcher;
    std::thread([&] { watcher = watch(root, heard.tell()); }).join();

    spill(root / "lamp.json", "new");
    CHECK(heard.path("lamp.json"));
    CHECK(heard.losses == 0);
}

TEST_CASE_FIXTURE(Folder, "closing a watcher waits for a tell that's running") {
    std::atomic<bool> entered = false, returned = false;
    auto watcher = watch(root, [&](std::vector<files::path>, bool) {
        entered = true;
        std::this_thread::sleep_for(pause);
        returned = true;
    });

    spill(root / "lamp.json", "new");
    REQUIRE(raised(entered));
    watcher.reset();
    CHECK(returned);
}

TEST_CASE_FIXTURE(Folder, "a watcher can be closed again and again while files are being written") {
    std::atomic<bool> writing = true;
    std::thread writer([&] {
        for (int each = 0; writing; each++) spill(root / (std::to_string(each % 50) + ".json"), "new");
    });

    Heard heard;
    int opened = 0;
    for (int each = 0; each < closings; each++) opened += platform::Watcher::open(root, heard.tell()).ok() ? 1 : 0;

    writing = false;
    writer.join();
    CHECK(opened == closings);
}

TEST_CASE_FIXTURE(Folder, "watching a folder that isn't there is notFound") {
    auto opened = platform::Watcher::open(root / "gone", [](std::vector<files::path>, bool) {});
    REQUIRE_FALSE(opened.ok());
    CHECK(opened.error().code == "notFound");
}

TEST_CASE_FIXTURE(Folder, "watching a file is invalid") {
    auto opened = platform::Watcher::open(from, [](std::vector<files::path>, bool) {});
    REQUIRE_FALSE(opened.ok());
    CHECK(opened.error().code == "invalid");
}
