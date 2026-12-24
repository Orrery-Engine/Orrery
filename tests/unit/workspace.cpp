#include "hub/workspace.h"

#include "core/platform.h"

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <string>
#include <system_error>
#include <thread>

using orrery::Address;
namespace files = std::filesystem;

namespace {

const std::string token = "0123456789abcdef0123456789abcdef";

struct Space {
    files::path root = files::temp_directory_path() / ("orrery workspace " + std::to_string(orrery::platform::pid()));
    files::path json = root / ".orrery" / "hub.json";

    Space() {
        files::remove_all(root);
        files::create_directories(root / ".orrery"); // claim makes it, before anybody writes there
    }
    ~Space() {
        std::error_code ignored;
        files::remove_all(root, ignored);
    }

    void spill(const std::string& text) { std::ofstream(json, std::ios::binary) << text; }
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
