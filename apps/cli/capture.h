// orrery capture, the short way to a picture. orrery-run takes it, and what it says is passed on.

#pragma once

#include "core/error.h"

#include <filesystem>
#include <map>
#include <string>

namespace orrery::capture {

// Takes the picture that words ask for, of the project in workspace, where words holds each param as
// it was typed. Prints the runner's document, or hands refuse what went wrong. Gives back the exit
// code.
int run(const std::filesystem::path& workspace, const std::map<std::string, std::string>& words, const std::string& maker,
        int (*refuse)(const Error&));

} // namespace orrery::capture
