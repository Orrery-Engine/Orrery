#include "hub/workspace.h"

#include "core/platform.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <string>
#include <system_error>
#include <thread>

using orrery::Address;
namespace files = std::filesystem;

namespace {

const std::string token = "these-words-stand-in-for-a-token";

// What a hub outside the project would have said, so that a read which gets there finds a good address.
const std::string otherToken = "a-second-set-of-words-not-secret";


std::string bytes(const files::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}


void put(const files::path& file, const std::string& text) { std::ofstream(file, std::ios::binary) << text; }


// Every file in a folder with its bytes.
std::map<files::path, std::string> everything(const files::path& folder) {
    std::map<files::path, std::string> found;
    for (const auto& entry : files::directory_iterator(folder)) {
        found[entry.path()] = bytes(entry.path());
    }

    return found;
}


// std::filesystem has nothing for a junction, so cmd makes it. The kind is mklink's: /J junction, none
// for a file link.
bool mklink(const std::wstring& kind, files::path at, files::path target) {
    auto command =
        L"mklink " + kind + L" \"" + at.make_preferred().native() + L"\" \"" + target.make_preferred().native() + L"\" >nul 2>&1";
    return _wsystem(command.c_str()) == 0;
}


// A link, taken away again when this goes, so that cleaning the folder up can't follow it.
struct Linked {
    files::path link;

    Linked(const std::wstring& kind, const files::path& at, const files::path& target) : link(at) { REQUIRE(mklink(kind, at, target)); }
    ~Linked() {
        std::error_code ignored;
        files::remove(link, ignored);
    }
};


// A refusal for a link, with neither token in any part of it.
template <class T> void turnedAway(const orrery::Result<T>& outcome, const std::string& path) {
    REQUIRE_FALSE(outcome.ok());
    const orrery::Error& error = outcome.error();
    CHECK(error.code == "invalid");
    CHECK(error.path == path);
    for (const std::string& part : {error.path, error.detail, error.want, error.got}) {
        CHECK(part.find(token) == std::string::npos);
        CHECK(part.find(otherToken) == std::string::npos);
    }
}


// The project and a folder outside it, both inside the test's own.
struct Space {
    files::path folder = files::temp_directory_path() / ("orrery workspace " + std::to_string(orrery::platform::pid()));
    files::path root = folder / "project";
    files::path outside = folder / "outside";
    files::path json = root / ".orrery" / "hub.json";

    Space() {
        files::remove_all(folder);
        files::create_directories(root / ".orrery"); // claim makes it, before anybody writes there
        files::create_directories(outside);
    }
    ~Space() {
        std::error_code ignored;
        files::remove_all(folder, ignored);
    }

    void spill(const std::string& text) { put(json, text); }

    // A good address and one other file, outside the project.
    void fillOutside() {
        put(outside / "hub.json", "{\"pid\": 7, \"port\": 80, \"token\": \"" + otherToken + "\"}");
        put(outside / "notes.txt", "keep me");
    }

    void tokenStayedIn() {
        for (const auto& [file, text] : everything(outside)) {
            CAPTURE(file);
            CHECK(text.find(token) == std::string::npos);
        }
    }

    // False where Windows won't make a file link. CI's machine has the right, so there it fails.
    bool fileLinks() {
        put(folder / "probe", "probe");
        if (mklink(L"", folder / "probed", folder / "probe")) {
            files::remove(folder / "probed");
            return true;
        }

        size_t length = 0;
        getenv_s(&length, nullptr, 0, "CI");
        REQUIRE(length == 0);
        MESSAGE("Windows refused a file link here, so this case didn't run.");
        return false;
    }
};

} // namespace

TEST_CASE_FIXTURE(Space, "an address written to hub.json reads back, with no temporary file left") {
    REQUIRE(Address{42, 8080, token}.write(root).ok());
    auto read = Address::read(root);
    REQUIRE(read.ok());
    CHECK(read.value().pid == 42);
    CHECK(read.value().port == 8080);
    CHECK(read.value().token == token);
    CHECK_FALSE(files::exists(root / ".orrery" / "hub.json.tmp"));
}

TEST_CASE_FIXTURE(Space, "a workspace without hub.json has no address") {
    auto read = Address::read(root);
    REQUIRE_FALSE(read.ok());
    CHECK(read.error().code == "notFound");
}

TEST_CASE_FIXTURE(Space, "a broken or half-sensible hub.json is invalid") {
    const std::string quoted = "\"" + token + "\"";
    for (const std::string& text : {
             std::string(),
             std::string("{ \"pid\": 4"),
             std::string("[]"),
             "{\"pid\": 42, \"token\": " + quoted + "}",
             "{\"pid\": 42, \"port\": 0, \"token\": " + quoted + "}",
             "{\"pid\": 42, \"port\": 65536, \"token\": " + quoted + "}",
             "{\"port\": 80, \"token\": " + quoted + "}",
             "{\"pid\": 0, \"port\": 80, \"token\": " + quoted + "}",
             "{\"pid\": 4294967296, \"port\": 80, \"token\": " + quoted + "}",
             std::string("{\"pid\": 42, \"port\": 80}"),
             std::string("{\"pid\": 42, \"port\": 80, \"token\": \"short\"}"),
         }) {
        CAPTURE(text);
        spill(text);
        auto read = Address::read(root);
        REQUIRE_FALSE(read.ok());
        CHECK(read.error().code == "invalid");
        CHECK(read.error().path == ".orrery/hub.json");
    }
}

TEST_CASE_FIXTURE(Space, "writing hub.json waits for a reader to let go of the old one") {
    REQUIRE(Address{1, 1, token}.write(root).ok());
    std::ifstream reader(json);
    auto later = std::async(std::launch::async, [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        reader.close();
    });
    CHECK(Address{2, 2, token}.write(root).ok());
    later.wait();
    CHECK(Address::read(root).value().pid == 2);
}

TEST_CASE_FIXTURE(Space, "removing hub.json waits for a reader, and one that isn't there is fine") {
    REQUIRE(Address{1, 1, token}.write(root).ok());
    std::ifstream reader(json);
    auto later = std::async(std::launch::async, [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        reader.close();
    });
    CHECK(Address::remove(root).ok());
    later.wait();
    CHECK_FALSE(files::exists(json));
    CHECK(Address::remove(root).ok());
}

TEST_CASE_FIXTURE(Space, "a workspace can be claimed by one holder at a time") {
    {
        auto first = orrery::claim(root);
        REQUIRE(first.ok());
        auto second = orrery::claim(root);
        REQUIRE_FALSE(second.ok());
        CHECK(second.error().code == "busy");
    }
    CHECK(orrery::claim(root).ok());
}


TEST_CASE_FIXTURE(Space, "a junction at .orrery is refused and nothing outside changes") {
    fillOutside();
    files::remove(root / ".orrery");
    Linked junction(L"/J", root / ".orrery", outside);
    auto before = everything(outside);

    turnedAway(orrery::claim(root), ".orrery");
    turnedAway(Address{42, 8080, token}.write(root), ".orrery");
    turnedAway(Address::read(root), ".orrery");
    turnedAway(Address::remove(root), ".orrery");

    CHECK(everything(outside) == before);
    tokenStayedIn();
}


TEST_CASE_FIXTURE(Space, "a hard link at hub.json.tmp leaves the other file alone") {
    put(outside / "notes.txt", "keep me");
    files::create_hard_link(outside / "notes.txt", root / ".orrery" / "hub.json.tmp");

    turnedAway(Address{42, 8080, token}.write(root), ".orrery/hub.json.tmp");

    CHECK(bytes(outside / "notes.txt") == "keep me");
    CHECK_FALSE(files::exists(json));
    tokenStayedIn();
}


TEST_CASE_FIXTURE(Space, "a file link at hub.json is refused and the file it names stays") {
    if (!fileLinks()) {
        return;
    }
    fillOutside();
    Linked link(L"", json, outside / "hub.json");
    auto before = everything(outside);

    turnedAway(Address{42, 8080, token}.write(root), ".orrery/hub.json");
    turnedAway(Address::read(root), ".orrery/hub.json");
    turnedAway(Address::remove(root), ".orrery/hub.json");

    CHECK(files::is_symlink(json));
    CHECK(everything(outside) == before);
    tokenStayedIn();
}


TEST_CASE_FIXTURE(Space, "a file link at lock is refused and nothing is made outside") {
    if (!fileLinks()) {
        return;
    }
    Linked link(L"", root / ".orrery" / "lock", outside / "lock");

    turnedAway(orrery::claim(root), ".orrery/lock");

    CHECK(everything(outside).empty());
}
