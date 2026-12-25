// What the engine asks Windows for, asked of the real Windows.
#include "core/platform.h"

#include <doctest/doctest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <corecrt_startup.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <httplib.h>
#include <io.h>
#include <memory>
#include <mutex>
#include <process.h>
#include <set>
#include <share.h>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

namespace platform = orrery::platform;
namespace files = std::filesystem;

// The longest a test waits to be told something. Far more than it takes, for a machine that's busy building.
constexpr std::chrono::seconds heardWithin{10};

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

TEST_CASE("the cache folder is the one ORRERY_CACHE names, or else under the local data folder") {
    // Put back afterwards, as another case may start a program that reads it.
#pragma warning(push)
#pragma warning(disable : 4996) // nothing here changes the environment meanwhile
    const wchar_t* set = _wgetenv(L"ORRERY_CACHE");
    const std::wstring before = set ? set : L"";
    const files::path named = L"C:\\a cache \u706F \u00E9";

    REQUIRE(_wputenv_s(L"ORRERY_CACHE", named.c_str()) == 0);
    auto chosen = platform::cache();
    REQUIRE(_wputenv_s(L"ORRERY_CACHE", L"") == 0);
    auto usual = platform::cache();
    _wputenv_s(L"ORRERY_CACHE", before.c_str());

    REQUIRE(chosen.ok());
    CHECK(chosen.value() == named);
    REQUIRE(usual.ok());
    CHECK(usual.value() == files::path(_wgetenv(L"LOCALAPPDATA")) / "Orrery" / "cache");
#pragma warning(pop)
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
    auto deadline = std::chrono::steady_clock::now() + heardWithin;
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
        return more.wait_for(lock, heardWithin, [&] { return paths.contains(wanted); });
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
        return more.wait_for(lock, heardWithin, [&] { return losses > 0; });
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


// The other program in the tests below is this one. A test case marked skip is what it does, and only runs when a test
// starts tests.exe with its name, followed by whatever it's to be given.

// Seconds. Only a hang gets this far, so a test can't fail because the computer is busy.
constexpr double patience = 60;

// Seconds a started program waits to be told to go on, so that a failed test leaves nothing running for good.
constexpr double stranded = 120;


// Has the wide command line split, which the narrow main of tests.exe doesn't do.
static void widen() { REQUIRE(_configure_wide_argv(_crt_argv_unexpanded_arguments) == 0); }


static std::string utf8(const files::path& path) {
    auto text = path.u8string();
    return {text.begin(), text.end()};
}


static files::path unicode(const std::string& text) { return std::u8string(text.begin(), text.end()); }


static std::string hex(const std::string& text) {
    std::string digits = "=";
    for (unsigned char byte : text) {
        digits += "0123456789abcdef"[byte >> 4];
        digits += "0123456789abcdef"[byte & 15];
    }
    return digits;
}


// This test program's own file.
static files::path self() {
    widen();
    wchar_t* file = nullptr;
    REQUIRE(_get_wpgmptr(&file) == 0);
    return file;
}


// What a started program was given after the three arguments that choose what it does.
static std::vector<std::string> given() {
    widen();
    std::vector<std::string> arguments;
    for (int index = 4; index < __argc; index++) {
        arguments.push_back(utf8(__wargv[index]));
    }
    return arguments;
}


// The arguments that make tests.exe play one of the programs below.
static std::vector<std::string> playing(const char* part, const std::vector<std::string>& arguments = {}) {
    std::vector<std::string> all{"--no-skip", "--no-intro", std::string("--test-case=") + part};
    all.insert(all.end(), arguments.begin(), arguments.end());
    return all;
}


// A program that has to have started for the test to go on.
static platform::Program started(const std::vector<std::string>& arguments, const files::path& file = self()) {
    auto program = platform::Program::start(file, arguments);
    REQUIRE(program.ok());
    return std::move(program.value());
}


// Looks again and again until it's so, or only a hang could explain that it isn't.
static bool eventually(const auto& so) {
    auto deadline = platform::now() + patience;
    while (!so()) {
        if (platform::now() > deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}


static void say(const std::string& text) {
    std::fputs(text.c_str(), stdout);
    std::fflush(stdout);
}


// Leaves without doctest's summary, and without tidying anything up.
[[noreturn]] static void quit(int code) {
    std::fflush(stdout);
    std::_Exit(code);
}


static bool awaited(const std::string& file) {
    auto deadline = platform::now() + stranded;
    while (!files::exists(unicode(file)) && platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return files::exists(unicode(file));
}


// Says each argument in hex, so that a newline or a space in one can't be mistaken.
TEST_CASE("childRepeats" * doctest::skip()) {
    for (const auto& argument : given()) {
        say(hex(argument) + "\n");
    }
    quit(7);
}


// Waits for the first file, then writes the second.
TEST_CASE("childWaits" * doctest::skip()) {
    auto arguments = given();
    say("ready\n");
    if (awaited(arguments[0])) {
        spill(unicode(arguments[1]), "done");
    }
    quit(0);
}


TEST_CASE("childStops" * doctest::skip()) { quit(259); }


// Half a line, then the rest once the file is there, and a last line with no newline.
TEST_CASE("childHalves" * doctest::skip()) {
    say("first\nhalf");
    awaited(given()[0]);
    say(" and whole\nlast");
    quit(0);
}


// Two million lines with nothing on them, which is more than is kept, and one that says something.
TEST_CASE("childFloods" * doctest::skip()) {
    std::string block(1000, '\n');
    for (int each = 0; each < 2000; each++) {
        std::fputs(block.c_str(), stdout);
    }
    say("newest\n");
    quit(0);
}


// Many empty lines and then gone, to keep the reader busy to the last. Too few for any to be dropped.
constexpr int chatter = 10'000;

TEST_CASE("childChatters" * doctest::skip()) {
    // A byte a line, so that what's still in the pipe at the end holds as many lines as it can.
    REQUIRE(_setmode(_fileno(stdout), _O_BINARY) != -1);
    say(std::string(chatter, '\n'));
    quit(0);
}


// Two and a half times the longest line, and no newline.
TEST_CASE("childRambles" * doctest::skip()) {
    say(std::string(5 * 512 * 1024, 'a'));
    quit(0);
}


// Starts one that waits, says its number, and is gone while still holding it.
TEST_CASE("childAbandons" * doctest::skip()) {
    auto inner = started(playing("childWaits", given()));
    say(std::to_string(inner.pid()) + "\n");
    quit(0);
}


// Holds on to whatever it was handed, without printing, until the file is there.
TEST_CASE("childHolds" * doctest::skip()) {
    awaited(given()[0]);
    quit(0);
}


// Starts one the old way, which hands it our end of the pipe, and ends first.
TEST_CASE("childBequeaths" * doctest::skip()) {
    auto arguments = given();
    auto quoted = [](const files::path& path) { return L"\"" + path.wstring() + L"\""; };
    auto program = self();
    auto name = quoted(program), go = quoted(unicode(arguments[0]));
    say("half");
    auto child =
        _wspawnl(_P_NOWAIT, program.c_str(), name.c_str(), L"--no-skip", L"--no-intro", L"--test-case=childHolds", go.c_str(), nullptr);
    quit(child == -1 ? 1 : 0);
}


TEST_CASE_FIXTURE(Folder, "a started program's lines arrive as it prints them") {
    auto program = started(playing("childWaits", {utf8(root / "go"), utf8(root / "done")}));

    CHECK(program.line(patience) == "ready");
    CHECK_FALSE(program.wait(0));

    spill(root / "go", "");
    CHECK(program.wait(patience) == 0);
    CHECK_FALSE(program.line(patience));
}


TEST_CASE("each argument arrives exactly as it was sent") {
    const std::vector<std::string> sent{
        "a space",
        "",
        "a \"quote\"",
        "\"",
        "ends in a backslash\\",
        "two at the end\\\\",
        "one before a quote\\\"x",
        "two before a quote\\\\\"x",
        "C:\\with space\\",
        "a\ttab",
        "a\nnewline",
        "%PATH%",
        "a&b|c>d^e",
        "\xE7\x81\xAF \xC3\xA9 \xD9\x85\xD8\xB5 \xF0\x9F\x98\x80",
    };
    auto program = started(playing("childRepeats", sent));

    for (const auto& argument : sent) {
        CHECK(program.line(patience) == hex(argument));
    }
    CHECK_FALSE(program.line(patience));
    CHECK(program.wait(patience) == 7);
}


TEST_CASE_FIXTURE(Folder, "a program in a folder with spaces and accents in its name starts") {
    auto folder = root / u8"a program é 灯";
    files::create_directories(folder);
    files::copy_file(self(), folder / u8"the tests é.EXE");

    auto program = started(playing("childRepeats", {"x"}), folder / u8"the tests é.EXE");
    CHECK(program.line(patience) == hex("x"));
    CHECK(program.wait(patience) == 7);
}


// Checks that start refuses, naming the file and saying why.
static void refusedStart(const files::path& file, const std::vector<std::string>& arguments, const std::string& code) {
    auto program = platform::Program::start(file, arguments);
    REQUIRE_FALSE(program.ok());
    CHECK(program.error().code == code);
    CHECK(program.error().path == utf8(file));
    CHECK_FALSE(program.error().detail.empty());
}


TEST_CASE_FIXTURE(Folder, "starting a program that isn't there is refused") {
    refusedStart(root / u8"né.exe", {}, "notFound");
    refusedStart(root / "gone.cmd", {}, "notFound");
}


TEST_CASE_FIXTURE(Folder, "what isn't a program, or couldn't arrive as sent, is refused") {
    spill(root / "text.exe", "not a program");
    spill(root / "script.CMD", "@echo off");

    refusedStart(root / "text.exe", {}, "invalid");
    refusedStart(root / "script.CMD", {}, "invalid");
    refusedStart(self(), {std::string("a\0b", 3)}, "invalid");
    refusedStart(self(), {"broken \xFF"}, "invalid");
    refusedStart(self(), {std::string(32767, 'a')}, "range");
}


TEST_CASE_FIXTURE(Folder, "a started program is gone once nobody holds it, unless it was left") {
    auto arguments = playing("childWaits", {utf8(root / "go"), utf8(root / "done")});
    uint32_t pid = 0;
    {
        auto held = started(arguments);
        pid = held.pid();
        REQUIRE(held.line(patience) == "ready");
    }
    CHECK(eventually([&] { return !platform::alive(pid); }));

    {
        auto left = started(arguments);
        pid = left.pid();
        REQUIRE(left.line(patience) == "ready");
        left.leave();
    }
    CHECK(platform::alive(pid));

    spill(root / "go", "");
    CHECK(eventually([&] { return slurp(root / "done") == "done"; }));
    CHECK(eventually([&] { return !platform::alive(pid); }));
}


TEST_CASE_FIXTURE(Folder, "a started program holds none of our files") {
    auto file = root / "held.txt";
    int held = -1;
    // The CRT's handles can be inherited, so a program started the usual way would get this one.
    REQUIRE(_wsopen_s(&held, file.c_str(), _O_CREAT | _O_WRONLY, _SH_DENYNO, _S_IREAD | _S_IWRITE) == 0);
    auto program = started(playing("childWaits", {utf8(root / "go"), utf8(root / "done")}));
    REQUIRE(program.line(patience) == "ready");
    _close(held);

    std::error_code failed;
    files::remove(file, failed);
    CHECK_FALSE(failed);
    CHECK_FALSE(program.wait(0));
}


// A socket listening on this computer, made the plain way, which gives a handle that can be inherited. httplib's own
// never are. 0 takes any free port.
static socket_t listening(uint16_t port) {
    auto made = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    REQUIRE(made != INVALID_SOCKET);
    REQUIRE(httplib::set_socket_opt(made, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(port);
    REQUIRE(bind(made, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0);
    REQUIRE(listen(made, 1) == 0);
    return made;
}


TEST_CASE_FIXTURE(Folder, "a started program holds none of our sockets") {
    auto ours = listening(0);
    sockaddr_in address{};
    int size = sizeof(address);
    REQUIRE(getsockname(ours, reinterpret_cast<sockaddr*>(&address), &size) == 0);

    auto program = started(playing("childWaits", {utf8(root / "go"), utf8(root / "done")}));
    REQUIRE(program.line(patience) == "ready");
    closesocket(ours);

    // The port is only free again if the program has no handle on the socket that had it.
    closesocket(listening(ntohs(address.sin_port)));
    CHECK_FALSE(program.wait(0));
}


TEST_CASE_FIXTURE(Folder, "a program gone without tidying up takes what it started with it") {
    // Held to the end, as letting go of it would end the inner one too.
    auto outer = started(playing("childAbandons", {utf8(root / "go"), utf8(root / "done")}));
    auto said = outer.line(patience);
    REQUIRE(said);
    auto inner = static_cast<uint32_t>(std::stoul(*said));

    CHECK(outer.wait(patience) == 0);
    CHECK(eventually([&] { return !platform::alive(inner); }));
}


TEST_CASE_FIXTURE(Folder, "half a line stays until it's finished, and the last needs no newline") {
    auto program = started(playing("childHalves", {utf8(root / "go")}));
    REQUIRE(program.line(patience) == "first");
    CHECK_FALSE(program.line(0.05));

    spill(root / "go", "");
    CHECK(program.line(patience) == "half and whole");
    CHECK(program.line(patience) == "last");
    CHECK_FALSE(program.line(patience));
}


TEST_CASE_FIXTURE(Folder, "a program's lines end with it, though something else holds its pipe") {
    auto program = started(playing("childBequeaths", {utf8(root / "go")}));
    // Both are only said once the lines have ended, and whoever holds the pipe is waiting for go.
    CHECK(program.line(patience) == "half");
    CHECK_FALSE(program.line(patience));
    CHECK(program.wait(0) == 0);
    spill(root / "go", "");
}


TEST_CASE("a program nobody reads isn't held up, and its oldest lines are dropped") {
    auto program = started(playing("childFloods"));
    REQUIRE(program.wait(patience) == 0);

    auto first = program.line(patience);
    REQUIRE(first);
    REQUIRE(first->ends_with(" lines were dropped here, as nobody took them in time]"));
    REQUIRE(first->starts_with("["));
    size_t dropped = std::stoul(first->substr(1));

    size_t count = 0, said = 0;
    std::string newest;
    while (auto line = program.line(patience)) {
        count++;
        said += line->find("dropped") != std::string::npos;
        newest = *line;
    }
    CHECK(said == 0);
    CHECK(newest == "newest");
    // Every line it printed is counted once, as dropped or as given.
    CHECK(dropped + count == 2'000'001);
    // Each empty one still costs something to keep, so a good half of them went.
    CHECK(count < 1'000'000);
}


// Taken flat out from the start, so that line can find the program ended while the reader is still behind.
TEST_CASE("no line is lost when a program ends while its lines are being taken") {
    // Only the last moment of each program can lose one, so there are many. With finish no longer emptying the pipe, this
    // failed 10 times in 20, so a pass here is a good sign and a failure is a real loss.
    for (int run = 0; run < 30; run++) {
        auto program = started(playing("childChatters"));
        int count = 0;
        while (program.line(patience)) {
            count++;
        }
        CHECK(count == chatter);
    }
}


TEST_CASE("a line that passes a megabyte with no end comes in pieces") {
    auto program = started(playing("childRambles"));
    std::vector<size_t> sizes;
    while (auto line = program.line(patience)) {
        sizes.push_back(line->size());
    }
    CHECK(sizes == std::vector<size_t>{1024 * 1024, 1024 * 1024, 512 * 1024});
}


TEST_CASE_FIXTURE(Folder, "stopping ends a program, and one that ends by itself gives its code") {
    auto running = started(playing("childWaits", {utf8(root / "go"), utf8(root / "done")}));
    CHECK_FALSE(running.wait(-1));
    running.stop();
    CHECK(running.wait(patience) == 1);

    // 259 is also what Windows calls still running.
    auto ending = started(playing("childStops"));
    CHECK(ending.wait(1e300) == 259);
}


TEST_CASE("the running program's path is the test program's own") { CHECK(platform::executable() == self()); }
