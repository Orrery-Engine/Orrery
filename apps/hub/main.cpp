// orrery-hub <workspace> serves the project in that folder until Ctrl+C or Ctrl+Break. It exits with 0 then, with 2 when
// somebody else has the project and with 1 when it can't start.

#include "core/platform.h"
#include "describe/builtin.h"
#include "hub/hub.h"
#include "hub/server.h"
#include "hub/watch.h"
#include "hub/workspace.h"
#include "project/project.h"

#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>

using namespace orrery;

// In s, how long to wait on a lock with no hub behind it. The holder may be a hub that's still starting, or orrery
// commands writing one after another. A hub that gives up behind them leaves no hub at all, so it waits as long as
// orrery does.
constexpr double patience = 10.0;

static std::atomic<bool> stopping = false;

// Windows runs this on a thread of its own, so it only wakes main.
static void stop(int signal) {
    // The default is put back before each call, and a second Ctrl+C would then end the process partway through closing.
    std::signal(signal, stop);
    stopping = true;
    stopping.notify_all();
}

static int refuse(const Error& error) {
    std::fprintf(stderr, "%s %s: %s %s\n", error.code.c_str(), error.path.c_str(), error.detail.c_str(), error.got.c_str());
    return 1;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "Give the project's folder: orrery-hub <workspace>\n");
        return 1;
    }
    const std::filesystem::path workspace = argv[1];
    // Before the claim, so that no .orrery folder is made where there's no project. This only looks for project.json.
    auto project = Project::open(workspace);
    if (!project.ok()) return refuse(project.error());

    // Declared before everything that reads or writes the project, so that it's let go of last.
    auto lock = claim(workspace);
    auto deadline = platform::now() + patience;
    while (!lock.ok()) {
        if (lock.error().code != "busy") return refuse(lock.error());
        auto there = Address::read(workspace);
        if (there.ok() && platform::alive(there.value().pid)) {
            std::fprintf(stderr, "a hub is already running here (process %u)\n", there.value().pid);
            return 2;
        }
        if (platform::now() > deadline) {
            std::fprintf(stderr, "Something else has the project. Wait for it to finish, then start the hub again.\n");
            return 2;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        lock = claim(workspace);
    }

    // With the lock held, a hub.json here was left by a hub that has gone, whichever process has its number now. It goes
    // at once, or a hub refused while this one starts would name that process.
    auto cleared = Address::remove(workspace);
    if (!cleared.ok()) return refuse(cleared.error());
    std::signal(SIGINT, stop);
    std::signal(SIGBREAK, stop);

    project.value().sweep();
    Schema schema;
    builtin(schema);
    Migrations migrations;
    auto hub = Hub::open(workspace, schema, migrations);
    if (!hub.ok()) return refuse(hub.error());

    // Declared after the hub, so that it's let go of before the hub on every way out.
    auto watch = Watch::open(*hub.value(), workspace);
    if (!watch.ok()) return refuse(watch.error());

    std::array<uint8_t, 16> secret{};
    auto drawn = platform::random(secret);
    if (!drawn.ok()) return refuse(drawn.error());
    std::string token;
    for (auto byte : secret) {
        token += "0123456789abcdef"[byte >> 4];
        token += "0123456789abcdef"[byte & 15];
    }

    Server server(*hub.value(), token);
    auto port = server.listen();
    if (!port.ok()) return refuse(port.error());
    auto written = Address{platform::pid(), port.value(), token}.write(workspace);
    if (!written.ok()) return refuse(written.error());

    stopping.wait(false);
    // The server, then hub.json. The watch, the hub and the lock go as main returns, in that order.
    server.stop();
    auto removed = Address::remove(workspace);
    if (!removed.ok()) return refuse(removed.error());
    return 0;
}
