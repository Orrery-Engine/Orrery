// Waits for each changed file to go still, then tells the hub.
#include "hub/watch.h"

#include "core/jobs.h"
#include "project/links.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <system_error>
#include <utility>

namespace orrery {

namespace disk = std::filesystem;

// How long a file's size and write time have to stay the same before it's read. Editors and git write in several steps,
// and reading between two of them would take in half a file.
constexpr std::chrono::milliseconds stillness{50};

// The pause between two looks at the files that are waiting. Short beside stillness, so it adds little to the wait.
constexpr std::chrono::milliseconds glance{10};

// The hub writes .tmp files itself and swaps them in, and .orrery is its own.
static bool ignored(const disk::path& path) { return path.extension() == ".tmp" || *path.begin() == ".orrery"; }

// Whether a folder at this path from the root can have the hub's files in it. Git makes and removes many elsewhere.
static bool holdsFiles(const disk::path& folder) {
    return *folder.begin() == "scenes" || *folder.begin() == "settings" || *folder.begin() == "prefabs";
}

Result<std::unique_ptr<Watch>> Watch::open(Hub& hub, const disk::path& root) {
    std::unique_ptr<Watch> watch(new Watch(hub, root));

    auto watcher = platform::Watcher::open(
        root, [watch = watch.get()](std::vector<disk::path> changed, bool lost) { watch->hear(std::move(changed), lost); });
    if (!watcher.ok()) return watcher.error();
    watch->watcher = std::move(watcher.value());

    // A file can have changed between the hub loading it and the watching starting.
    hub.rescan();
    watch->thread = std::thread(&Watch::follow, watch.get());
    return watch;
}

Watch::~Watch() {
    {
        std::lock_guard lock(guard);
        stopping = true;
    }
    wake.notify_all();

    if (thread.joinable()) thread.join();
}

void Watch::hear(std::vector<disk::path> changed, bool lost) {
    {
        std::lock_guard lock(guard);
        arrived.changed.insert(changed.begin(), changed.end());
        arrived.lost |= lost;
    }
    wake.notify_all();
}

Watch::State Watch::look(const disk::path& file) {
    std::error_code failed;
    State state{disk::status(file, failed).type()};

    // Either of these can fail for a file that goes just now, and the next look then finds it different.
    if (state.type == disk::file_type::regular) state.size = disk::file_size(file, failed);
    if (state.type == disk::file_type::regular || state.type == disk::file_type::directory)
        state.written = disk::last_write_time(file, failed);
    return state;
}

void Watch::follow() {
    std::map<disk::path, Seen> waiting;

    for (;;) {
        News news;
        {
            std::unique_lock lock(guard);
            // With nothing waiting it sleeps until it's told something, so that an idle hub uses no processor.
            if (waiting.empty())
                wake.wait(lock, [&] { return stopping || arrived.lost || !arrived.changed.empty(); });
            else
                wake.wait_for(lock, glance, [&] { return stopping; });

            if (stopping) return;
            news = std::exchange(arrived, {});
        }

        const auto now = std::chrono::steady_clock::now();
        for (const auto& path : news.changed)
            if (!ignored(path)) waiting.insert_or_assign(path, Seen{look(root / path), now});

        bool everything = news.lost;
        std::vector<disk::path> quiet; // the ones that have stopped changing

        for (auto& [path, seen] : waiting) {
            const State state = look(root / path);
            if (state != seen.state)
                seen = {state, now};
            else if (state.type != disk::file_type::none && now - seen.since >= stillness)
                quiet.push_back(path);
        }

        // A file that another program won't share for reading isn't finished, whatever its size says. They're opened side by
        // side, as a virus scanner can hold up the first open of a file just written, and 500 in turn took over 10 s.
        std::vector<char> unreadable(quiet.size());
        each(quiet.size(), [&](size_t index) {
            const auto file = root / quiet[index];
            // A link isn't opened, which would read through it. It goes on as ready, and the hub
            // refuses it and says why.
            unreadable[index] = waiting.at(quiet[index]).state.type == disk::file_type::regular && unlinked(root, quiet[index]).ok() &&
                                !std::ifstream(file).is_open();
        });

        std::vector<disk::path> ready;
        for (size_t index = 0; index < quiet.size(); index++) {
            if (unreadable[index]) continue;

            // A path that has gone can't be asked what it was. The hub's files all end in .json, so anything else was a folder.
            const auto& path = quiet[index];
            const auto type = waiting.at(path).state.type;
            const bool gone = type == disk::file_type::not_found;
            if (type == disk::file_type::directory || (gone && path.extension() != ".json"))
                everything |= holdsFiles(path);
            else
                ready.push_back(path);
            waiting.erase(path);
        }

        if (news.lost && !watcher->listening())
            std::fprintf(stderr, "The project's folder can't be read any more, so edits made to its files are no longer heard. "
                                 "Check the folder, then start the hub again.\n");
        if (everything) hub.rescan();
        if (!ready.empty()) hub.outside(ready);
    }
}

} // namespace orrery
