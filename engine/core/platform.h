#pragma once

#include "core/error.h"

#include <cstdint>
#include <filesystem>

// What the engine asks the operating system for. Each system gets one file that answers, and windows.cpp is the first.
namespace orrery::platform {

// Moves from over to in one step, so that whoever reads to finds the old file or the new one. path in a refusal is to,
// and the code is notFound when from isn't there, busy when to is open elsewhere or read-only, and invalid otherwise.
Result<Ok> replace(const std::filesystem::path& from, const std::filesystem::path& to);

uint32_t pid();
bool alive(uint32_t pid); // true too for a process this one isn't allowed to open
uint64_t memory();        // this process's working set, in bytes
double now();             // seconds on a monotonic clock

} // namespace orrery::platform
