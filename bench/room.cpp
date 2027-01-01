// Starts orrery-run on the sample room, with a cache and shaders of a benchmark's own.

#include "bench/room.h"
#include "bench/bench.h"

#include <cstdlib>

namespace orrery::bench::room {

// From the repository's root. The runner only reads it, so it's run where it stands.
static const std::filesystem::path sample = "samples/room";


// Gives back the runner, under way.
Result<Runner> start(const std::vector<std::string>& more) {
    std::vector<std::string> arguments{platform::spell(std::filesystem::absolute(sample)), "scene=Room", "camera=Camera", "size=1920x1080"};
    arguments.insert(arguments.end(), more.begin(), more.end());

    auto started = platform::Program::start(std::filesystem::absolute(built / "orrery-run.exe"), arguments);
    if (!started.ok()) {
        return started.error();
    }

    return Runner{new platform::Program(std::move(started.value()))};
}


Variable::Variable(const wchar_t* name, const std::filesystem::path& folder) : name(name) {
    // The length counts the zero on the end, and is 0 for a variable that isn't set.
    size_t length = 0;
    _wgetenv_s(&length, nullptr, 0, name);
    // The second call ends the program if it's given no room, so it's made only for a value.
    if (length) {
        before.resize(length);
        _wgetenv_s(&length, before.data(), before.size(), name);
    }

    _wputenv_s(name, folder.c_str());
}


// An empty value takes the variable away, as it was.
Variable::~Variable() { _wputenv_s(name, before.c_str()); }

} // namespace orrery::bench::room
