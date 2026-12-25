// Starting orrery-editor as somebody would, and reading the pictures it saves. The build puts it in
// build/dev.
#pragma once

#include "gpu.h"

#include "core/picture.h"
#include "core/platform.h"

#include <cstdint>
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
