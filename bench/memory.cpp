// How much memory a hub holds with a big scene loaded.

#include "bench/bench.h"
#include "bench/scene.h"
#include "bench/served.h"
#include "link/ask.h"

namespace orrery::bench {

// The objects in the scene the hub loads.
constexpr int objects = 10000;
// In bytes. The MB that Task Manager shows.
constexpr double megabyte = 1024 * 1024;


// The working set that a fresh hub reports, in MB.
Result<Figures> hubMemory() {
    Scratch scratch;
    auto level = generate(scratch.folder, objects);
    if (!level.ok()) {
        return level.error();
    }

    auto hub = serve(scratch.folder);
    if (!hub.ok()) {
        return hub.error();
    }

    const auto& address = hub.value().address;
    auto status = ask(address.port, address.token, {"status", Json::Map(), "bench"});
    if (!status.ok()) {
        return status.error();
    }

    auto bytes = status.value()["memory"].asInt();
    return Figures{{"memory", bytes / megabyte}};
}

} // namespace orrery::bench
