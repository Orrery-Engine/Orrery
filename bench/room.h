// orrery-run on the sample room, as the benchmarks that draw start it.
#pragma once

#include "bench/served.h"
#include "core/error.h"
#include "core/platform.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace orrery::bench::room {

// A runner that's ended, and waited for, when this goes.
using Runner = std::unique_ptr<platform::Program, End>;

// Starts a runner on samples/room, from its camera at 1920 by 1080, with these arguments as well.
Result<Runner> start(const std::vector<std::string>& more);


// Names a folder in a variable of the environment, which a runner started meanwhile is given, and
// puts back what was there when this goes.
struct Variable {
    Variable(const wchar_t* name, const std::filesystem::path& folder);
    ~Variable();
    Variable(const Variable&) = delete;

    const wchar_t* name;
    std::wstring before;
};

} // namespace orrery::bench::room
