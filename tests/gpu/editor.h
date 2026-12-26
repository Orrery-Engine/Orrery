// Starting orrery-editor as somebody would, and reading the pictures it saves. The build puts it in
// build/dev.
#pragma once

#include "gpu.h"

#include "core/picture.h"
#include "core/platform.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>


// Seconds that only a hang would reach.
constexpr double editorHang = 300;


// What the program printed, and what it exited with.
struct Ended {
    int code = 0;
    std::string printed;
};


// Runs the program to its end.
inline Ended edit(const std::vector<std::string>& arguments) {
    auto file = repository() / "build/dev/orrery-editor.exe";
    auto program = orrery::platform::Program::start(file, arguments);
    REQUIRE(program.ok());

    Ended ended;
    while (auto line = program.value().line(editorHang)) {
        ended.printed += *line + "\n";
    }

    auto code = program.value().wait(editorHang);
    REQUIRE(code.has_value());
    ended.code = *code;
    return ended;
}


// A picture the program saved.
inline orrery::Picture saved(const std::filesystem::path& file) {
    auto bytes = slurp(file);
    std::span encoded(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
    auto picture = orrery::platform::decode(encoded);
    REQUIRE(picture.ok());
    return picture.value();
}


// A script in a file of the test's own.
inline std::string scripted(const Temporary& folder, const std::string& text) {
    std::filesystem::create_directories(folder.path);
    auto file = folder.path / "test.script";
    std::ofstream(file, std::ios::binary) << text;
    return orrery::platform::spell(file);
}


// How many lines --count printed for a script.
inline int frames(const std::string& script, const std::string& movement = "on") {
    Temporary folder{L"orrery count"};
    auto ended = edit({"--sheet", "--count", "--movement", movement, "--script", scripted(folder, script)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);

    int count = 0;
    for (size_t at = ended.printed.find("frame "); at != std::string::npos; at = ended.printed.find("frame ", at + 1)) {
        count++;
    }
    return count;
}


// The sheet at 100% once a script has been played.
inline orrery::Picture played(const Temporary& folder, const std::string& script, const std::string& size = "1920x1080",
                              const std::string& movement = "on") {
    auto steps = scripted(folder, script);
    auto shot = folder.path / "test.png";

    auto ended = edit({"--sheet", "--size", size, "--movement", movement, "--script", steps, "--shot", orrery::platform::spell(shot)});
    INFO(ended.printed);
    REQUIRE(ended.code == 0);
    return saved(shot);
}
