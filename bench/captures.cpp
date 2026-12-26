// How long a capture takes: the first of a run, which opens the card, and the ones after it.

#include "bench/bench.h"
#include "bench/room.h"
#include "bench/scene.h"
#include "core/json.h"
#include "core/platform.h"

#include <algorithm>
#include <span>
#include <system_error>
#include <thread>

namespace orrery::bench {

namespace disk = std::filesystem;

// The starts that firstCapture's median is over, once the cache is filled.
constexpr int firsts = 10;
// The captures of the one run that laterCapture reads. The first opens the card and isn't counted.
constexpr int laters = 20;
// The captures each of two runners takes at once. Enough that, with one starting after the other and
// each spending a while opening the card, most are taken while both are at it.
constexpr int beside = 100;
// In s, how long a runner gets for its next picture or line, and then to end, so a stuck one fails.
constexpr double quietLimit = 60;
constexpr double exitLimit = 30;


// What a runner said of one capture, in ms from it being due.
struct Capture {
    double drawn; // to its pixels being in memory
    double ms;    // to its PNG being in place, in whole ms
};

// A runner and the pictures it was asked for, in the order it takes them.
struct Watched {
    platform::Program* runner;
    std::vector<disk::path> files;
    std::vector<double> seen; // when each of them was first there, in s on the clock
};


// Fills in when each picture appeared, for as long as any runner has more to come. It spins, as a
// sleep on Windows can run 15 ms long, which is a third of laterCapture's budget.
static void watch(std::span<Watched> runners) {
    double last = platform::now();
    bool waiting = true;

    while (waiting && platform::now() - last < quietLimit) {
        waiting = false;

        for (auto& each : runners) {
            // Asked before looking, so that a picture written just before the end isn't missed.
            bool ended = each.runner->wait(0).has_value();

            std::error_code ignored;
            while (each.seen.size() < each.files.size() && disk::exists(each.files[each.seen.size()], ignored)) {
                each.seen.push_back(platform::now());
                last = each.seen.back();
            }

            waiting = waiting || (!ended && each.seen.size() < each.files.size());
        }

        std::this_thread::yield();
    }
}


// Waits for the runner to end and gives back its captures, having checked that it took every one of
// them with no fault.
static Result<std::vector<Capture>> finished(platform::Program& runner, size_t wanted) {
    std::string said;
    while (auto line = runner.line(quietLimit)) {
        said += *line + "\n";
    }

    auto code = runner.wait(exitLimit);
    auto read = parse(said);
    bool ran = code == 0 && read.ok() && read.value()["captures"].isList() && read.value()["captures"].asList().size() == wanted &&
               read.value()["faults"].isList() && read.value()["faults"].asList().empty() && read.value()["problems"].isList() &&
               read.value()["problems"].asList().empty();
    if (!ran) {
        return Error{"invalid", "orrery-run", "The runner didn't take every capture soundly.", "", said};
    }

    std::vector<Capture> captures;
    for (const auto& each : read.value()["captures"].asList()) {
        captures.push_back({each["drawn"].asNumber(), each["ms"].asNumber()});
    }

    return captures;
}


// The ms from starting a runner to its one picture being there.
static Result<double> first(const disk::path& picture) {
    // An old one would be seen at once.
    std::error_code failed;
    disk::remove(picture, failed);
    if (failed) {
        return Error{"busy", platform::spell(picture), "The old picture couldn't be deleted.", "", failed.message()};
    }

    double started = platform::now();
    auto runner = room::start({"ticks=0", "capture=" + platform::spell(picture)});
    if (!runner.ok()) {
        return runner.error();
    }

    // Seen as it appears, since closing the card afterwards isn't part of a capture.
    Watched watched{runner.value().get(), {picture}, {}};
    watch({&watched, 1});

    auto captures = finished(*runner.value(), 1);
    if (!captures.ok()) {
        return captures.error();
    }
    if (watched.seen.empty()) {
        return Error{"notFound", platform::spell(picture), "The picture never appeared.", "", ""};
    }

    return (watched.seen.front() - started) * 1000;
}


// The first capture of a run, with the cache filled and with it empty.
Result<Figures> firstCapture() {
    Scratch scratch;
    std::error_code ignored;
    disk::create_directories(scratch.folder, ignored);
    room::Variable cache(L"ORRERY_CACHE", scratch.folder / "cache");
    const auto picture = scratch.folder / "first.png";

    // This one fills the cache.
    auto empty = first(picture);
    if (!empty.ok()) {
        return empty.error();
    }

    std::vector<double> times;
    for (int each = 0; each < firsts; each++) {
        auto time = first(picture);
        if (!time.ok()) {
            return time.error();
        }

        times.push_back(time.value());
    }

    return Figures{{"median", median(std::move(times))}, {"emptyCache", empty.value()}};
}


// Starts a runner that takes a picture after each of that many ticks, the level before the first
// among them, and gives back the runner and where the pictures will be.
static Result<std::pair<room::Runner, std::vector<disk::path>>> series(const disk::path& folder, const std::string& name, int count) {
    std::string at = "0";
    std::vector<disk::path> files{folder / (name + "-0.png")};

    for (int tick = 1; tick < count; tick++) {
        at += "," + std::to_string(tick);
        files.push_back(folder / (name + "-" + std::to_string(tick) + ".png"));
    }

    auto runner = room::start({"ticks=" + std::to_string(count - 1), "capture=" + platform::spell(folder / (name + ".png")), "at=" + at});
    if (!runner.ok()) {
        return runner.error();
    }

    return std::pair{std::move(runner.value()), std::move(files)};
}


// The drawn of each capture that one of two runners at once took while the other was capturing too.
static Result<std::vector<double>> together(const disk::path& folder) {
    auto one = series(folder, "one", beside);
    if (!one.ok()) {
        return one.error();
    }

    auto other = series(folder, "other", beside);
    if (!other.ok()) {
        return other.error();
    }

    Watched watched[] = {{one.value().first.get(), one.value().second, {}}, {other.value().first.get(), other.value().second, {}}};
    watch(watched);

    std::vector<Shot> shots[2];
    for (int which = 0; which < 2; which++) {
        auto captures = finished(*watched[which].runner, beside);
        if (!captures.ok()) {
            return captures.error();
        }
        if (watched[which].seen.size() != beside) {
            return Error{"notFound", "orrery-run", "Not every picture was seen to appear.", "", ""};
        }

        for (size_t each = 0; each < beside; each++) {
            double to = watched[which].seen[each];
            const Capture& capture = captures.value()[each];
            shots[which].push_back({to - capture.ms / 1000, to, capture.drawn});
        }
    }

    auto drawn = shared(shots[0], shots[1]);
    auto theirs = shared(shots[1], shots[0]);

    // As many from each as a run alone is read from, or the figure says little of two at once.
    if (drawn.size() < laters - 1 || theirs.size() < laters - 1) {
        auto got = std::to_string(drawn.size()) + " and " + std::to_string(theirs.size());
        return Error{"invalid", "orrery-run", "The two runners didn't capture at once for long enough.", "", got};
    }

    drawn.insert(drawn.end(), theirs.begin(), theirs.end());
    return drawn;
}


// The captures after the first, from one runner and from two at once.
Result<Figures> laterCapture() {
    Scratch scratch;
    std::error_code ignored;
    disk::create_directories(scratch.folder, ignored);
    room::Variable cache(L"ORRERY_CACHE", scratch.folder / "cache");

    // It fills the cache too, so that the two runners below don't both compile.
    auto alone = series(scratch.folder, "alone", laters);
    if (!alone.ok()) {
        return alone.error();
    }

    auto captures = finished(*alone.value().first, laters);
    if (!captures.ok()) {
        return captures.error();
    }

    std::vector<double> drawn, whole, png;
    for (const auto& each : std::span(captures.value()).subspan(1)) {
        drawn.push_back(each.drawn);
        whole.push_back(each.ms);
        png.push_back(each.ms - each.drawn);
    }

    auto two = together(scratch.folder);
    if (!two.ok()) {
        return two.error();
    }

    auto counted = static_cast<double>(two.value().size());
    return Figures{{"median", median(std::move(drawn))},
                   {"wholeFile", median(std::move(whole))},
                   {"png", median(std::move(png))},
                   {"twoRunners", median(std::move(two.value()))},
                   {"twoRunnersCounted", counted}};
}

} // namespace orrery::bench
