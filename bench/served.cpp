// Starts orrery-hub on a benchmark's project and ends it afterwards.

#include "bench/served.h"
#include "bench/bench.h"

#include <string>

namespace orrery::bench {

// In s. A hub reads every object before it says where it is, and a busy machine is slow at that.
constexpr double loadLimit = 120;
// In s, how often to look for hub.json, and how long a stopped hub gets to end.
constexpr double lookPause = 0.02;
constexpr double endLimit = 10;


// Stops it and waits, as its files can stay open until it has ended.
void End::operator()(platform::Program* program) const {
    program->stop();
    program->wait(endLimit);
    delete program;
}


// Gives back the hub and its address.
Result<Served> serve(const std::filesystem::path& project) {
    auto started = platform::Program::start(std::filesystem::absolute(built / "orrery-hub.exe"),
                                            {platform::spell(project)});
    if (!started.ok()) {
        return started.error();
    }

    Served served{{new platform::Program(std::move(started.value())), End{}}, {}};
    double deadline = platform::now() + loadLimit;

    while (platform::now() < deadline) {
        // An earlier hub's file would name another process.
        auto address = Address::read(project);
        if (address.ok() && address.value().pid == served.program->pid()) {
            served.address = address.value();
            return served;
        }

        if (served.program->wait(lookPause)) {
            auto said = served.program->line(0).value_or("");
            return Error{"invalid", "orrery-hub", "The hub ended before it was ready.", "", said};
        }
    }

    return Error{"busy", "orrery-hub", "The hub took too long to be ready.", "", ""};
}

} // namespace orrery::bench
