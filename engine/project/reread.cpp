// Reading a scene's object files, looking again for one that a save may have hidden for a moment.
#include "project/reread.h"

#include "core/jobs.h"
#include "core/platform.h"

#include <algorithm>
#include <chrono>
#include <span>
#include <thread>
#include <utility>

namespace orrery {

// Seconds that files which read as missing are tried again for, all of them together. The longest
// gap seen while a file was being swapped was 89 ms, over about 105,000 swaps with nothing else
// running, and a busy machine could have a longer one.
constexpr double longestWait = 0.25;

// The wait between one round of tries and the next. Windows may stretch it to about 15 ms.
constexpr std::chrono::milliseconds pause{5};


static bool gone(const Text& held) { return !held.text.ok() && held.text.error().code == "notFound"; }


// Reads each of these files, shared across the cores.
static void readInto(std::span<Text> files, const std::function<Result<std::string>(const std::filesystem::path&)>& read) {
    each(files.size(), [&](size_t index) { files[index].text = read(files[index].file); });
}


// Adds the files and links that only the second listing has, and reads those files.
static void addMissed(Texts& found, Objects again, const std::function<Result<std::string>(const std::filesystem::path&)>& read) {
    // Nearly always the two agree, and one look down the names costs a big level less than searching
    // and sorting them.
    bool same = std::ranges::equal(again.files, found.files, {}, {}, &Text::file) &&
                std::ranges::equal(again.links, found.links, {}, &Error::path, &Error::path);
    if (same) {
        return;
    }

    std::vector<Text> missed;
    for (auto& file : again.files) {
        if (!std::ranges::binary_search(found.files, file, {}, &Text::file)) {
            missed.push_back({std::move(file)});
        }
    }

    readInto(missed, read);

    for (auto& held : missed) {
        found.files.push_back(std::move(held));
    }

    // By name again, as which file stands for an ID depends on the order.
    std::ranges::sort(found.files, {}, &Text::file);

    for (auto& link : again.links) {
        if (std::ranges::find(found.links, link.path, &Error::path) == found.links.end()) {
            found.links.push_back(std::move(link));
        }
    }

    std::ranges::sort(found.links, {}, &Error::path);
}


// Tries the files that read as missing until each is there or the time is up.
static void waitForMissing(std::span<Text> files, const std::function<Result<std::string>(const std::filesystem::path&)>& read) {
    std::vector<size_t> missing;
    for (size_t index = 0; index < files.size(); index++) {
        if (gone(files[index])) {
            missing.push_back(index);
        }
    }

    // One deadline for all of them. Somebody switching branches can take thousands of files away at
    // once, and a wait for each would make the load crawl.
    double deadline = platform::now() + longestWait;
    bool late = false;

    while (!missing.empty() && !late) {
        std::this_thread::sleep_for(pause);

        // Asked before the tries, so that the last of them begins after the time is up.
        late = platform::now() >= deadline;
        each(missing.size(), [&](size_t index) {
            Text& held = files[missing[index]];
            held.text = read(held.file);
        });

        std::erase_if(missing, [&](size_t index) { return !gone(files[index]); });
    }
}


Result<Texts> reread(const std::function<Result<Objects>()>& list,
                     const std::function<Result<std::string>(const std::filesystem::path&)>& read) {
    auto first = list();
    if (!first.ok()) {
        return first.error();
    }

    Texts found;
    found.links = std::move(first.value().links);
    for (auto& file : first.value().files) {
        found.files.push_back({std::move(file)});
    }

    readInto(found.files, read);

    // Listed again only after the reading. Straight after the first listing, the second would likely
    // fall in the same gap and leave out the same file.
    if (auto again = list(); again.ok()) {
        addMissed(found, std::move(again.value()), read);
    }

    waitForMissing(found.files, read);
    return found;
}

} // namespace orrery
