// Watches a project's folder and tells its hub about the files that change there.
#pragma once

#include "core/error.h"
#include "core/platform.h"
#include "hub/hub.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

namespace orrery {

class Watch {
public:
    // Rescans before it returns, so the hub is up to date and nothing changed afterwards is missed. root is the project's
    // folder, and the hub has to outlive the watch. It refuses as platform::Watcher::open does.
    static Result<std::unique_ptr<Watch>> open(Hub& hub, const std::filesystem::path& root);

    // Waits for a call into the hub that's running. A file still waiting to go still is left.
    ~Watch();

    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

private:
    // What has been heard from the watcher and not yet looked at.
    struct News {
        std::set<std::filesystem::path> changed; // from the root
        bool lost = false;
    };

    // What one look at a path finds. A path is still once two looks far enough apart find the same.
    struct State {
        std::filesystem::file_type type = std::filesystem::file_type::none; // none when Windows won't say
        std::uintmax_t size = 0;
        std::filesystem::file_time_type written;

        bool operator==(const State&) const = default;
    };

    struct Seen {
        State state;
        std::chrono::steady_clock::time_point since; // when the state was last seen to change
    };

    Watch(Hub& hub, std::filesystem::path root) : hub(hub), root(std::move(root)) {}

    static State look(const std::filesystem::path& file);

    void hear(std::vector<std::filesystem::path> changed, bool lost); // on the watcher's thread
    void follow();                                                    // the watch's own thread

    Hub& hub;
    std::filesystem::path root;

    std::mutex guard; // over arrived and stopping, and never held while the hub is called
    std::condition_variable wake;
    News arrived;
    bool stopping = false;

    std::thread thread;
    std::unique_ptr<platform::Watcher> watcher; // last, so that it goes before what hear writes into
};

} // namespace orrery
