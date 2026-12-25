// How long orrery-run takes from being started to printing what one tick did.

#include "bench/bench.h"
#include "bench/scene.h"
#include "core/json.h"
#include "core/platform.h"

#include <string>

namespace orrery::bench {

// The scene with the budget, the big one that's only reported, and the starts of each.
constexpr int smallScene = 1000;
constexpr int bigScene = 10000;
constexpr int starts = 20;
// In s, how long a runner gets for each line and then to end, so that a stuck one fails.
constexpr double lineLimit = 60;


// Starts the runner once and gives back the ms until it printed, having checked that it ran.
static Result<double> launch(const std::filesystem::path& project, Id scene) {
    const auto runner = std::filesystem::absolute(built / "orrery-run.exe");

    double started = platform::now();
    auto program = platform::Program::start(
        runner, {platform::spell(project), "scene=" + scene.text(), "ticks=1"});
    if (!program.ok()) {
        return program.error();
    }

    auto line = program.value().line(lineLimit);
    double printed = platform::now();

    // It prints one document at the end, errors in the same lines.
    std::string said;
    while (line) {
        said += *line + "\n";
        line = program.value().line(lineLimit);
    }

    auto code = program.value().wait(lineLimit);
    auto read = parse(said);
    bool ran = code == 0 && read.ok() && read.value()["ticks"].asInt() == 1 &&
               read.value()["problems"].isList() && read.value()["problems"].asList().empty();
    if (!ran) {
        return Error{"invalid", "orrery-run", "The runner didn't run a tick of a sound scene.", "",
                     said};
    }

    return (printed - started) * 1000;
}


// The median start on a scene of that many objects, in ms.
static Result<double> starting(int objects) {
    Scratch scratch;
    auto level = generate(scratch.folder, objects);
    if (!level.ok()) {
        return level.error();
    }

    std::vector<double> times;
    for (int each = 0; each < starts; each++) {
        auto time = launch(scratch.folder, level.value().scene);
        if (!time.ok()) {
            return time.error();
        }

        times.push_back(time.value());
    }

    return median(std::move(times));
}


// The median start on the small scene, and on the big one.
Result<Figures> runnerStart() {
    auto small = starting(smallScene);
    if (!small.ok()) {
        return small.error();
    }

    auto big = starting(bigScene);
    if (!big.ok()) {
        return big.error();
    }

    return Figures{{"median", small.value()}, {"tenThousandMedian", big.value()}};
}

} // namespace orrery::bench
