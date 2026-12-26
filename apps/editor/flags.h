// What orrery-editor was asked for on its command line.
#pragma once

#include "core/error.h"
#include "core/picture.h"

#include <charconv>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

// The scales the page's pixels can be drawn at. Beyond them a panel has no room or no letters.
constexpr double leastScale = 0.5;
constexpr double mostScale = 4;


struct Size {
    int width = 0, height = 0;
};


// What somebody typed.
struct Typed {
    bool sheet = false, light = false;
    bool count = false;           // a line for each frame drawn
    bool state = false;           // what the editor holds, as it ends
    std::optional<Size> size;     // in pixels
    std::optional<double> scale;  // or else the screen's, and 1 with no window
    std::optional<bool> movement; // in place of what Windows says
    std::filesystem::path shot;   // empty for none
    std::filesystem::path script;

    // With either of these no window is opened, as somebody may be at the laptop.
    bool headless() const { return !shot.empty() || !script.empty(); }
};


// Two sides in pixels, as 1920x1080. Nothing for anything else.
inline std::optional<Size> sides(std::string_view text) {
    Size size;
    const char* end = text.data() + text.size();

    auto width = std::from_chars(text.data(), end, size.width);
    if (width.ec != std::errc() || width.ptr == end || *width.ptr != 'x') {
        return std::nullopt;
    }

    auto height = std::from_chars(width.ptr + 1, end, size.height);
    if (height.ec != std::errc() || height.ptr != end) {
        return std::nullopt;
    }

    bool drawable = size.width >= 1 && size.width <= orrery::sideLimit && size.height >= 1 && size.height <= orrery::sideLimit;
    return drawable ? std::optional(size) : std::nullopt;
}


// Reads the command line. The error's detail is a sentence for whoever typed it.
inline orrery::Result<Typed> flags(int count, char** words) {
    auto refused = [](const std::string& flag, const std::string& detail) { return orrery::Error{"invalid", flag, detail, "", ""}; };
    Typed typed;

    for (int index = 1; index < count; index++) {
        std::string flag = words[index];
        if (flag == "--sheet") {
            typed.sheet = true;
            continue;
        }
        if (flag == "--light") {
            typed.light = true;
            continue;
        }
        if (flag == "--count") {
            typed.count = true;
            continue;
        }
        if (flag == "--state") {
            typed.state = true;
            continue;
        }
        if (flag != "--size" && flag != "--scale" && flag != "--movement" && flag != "--shot" && flag != "--script") {
            return refused(flag, "orrery-editor takes nothing called " + flag +
                                     ". It takes --sheet, --script steps.script, --shot out.png, "
                                     "--size 1920x1080, --scale 1.5, --movement on, --light, "
                                     "--count and --state.");
        }

        // The rest are followed by a value.
        std::string value = index + 1 < count ? words[++index] : "";

        if (flag == "--size") {
            typed.size = sides(value);
            if (!typed.size) {
                return refused(flag, "--size takes a width and a height in pixels, from 1 to " + std::to_string(orrery::sideLimit) +
                                         ", such as 1920x1080.");
            }
        } else if (flag == "--scale") {
            double scale = 0;
            const char* end = value.data() + value.size();
            auto read = std::from_chars(value.data(), end, scale);
            bool whole = read.ec == std::errc() && read.ptr == end;
            // Written so that nan is refused too.
            if (!whole || !(scale >= leastScale && scale <= mostScale)) {
                return refused(flag, "--scale takes a number from 0.5 to 4, such as 1.5.");
            }
            typed.scale = scale;
        } else if (flag == "--movement") {
            if (value != "on" && value != "off") {
                return refused(flag, "--movement takes on or off.");
            }
            typed.movement = value == "on";
        } else if (value.empty() || value.starts_with("--")) {
            return refused(flag, flag == "--shot" ? "--shot takes the file to save, such as out.png."
                                                  : "--script takes the file to play, such as steps.script.");
        } else {
            (flag == "--shot" ? typed.shot : typed.script) = value;
        }
    }

    if (!typed.sheet) {
        return refused("", "There's nothing to open yet but the sample, with --sheet.");
    }

    return typed;
}
