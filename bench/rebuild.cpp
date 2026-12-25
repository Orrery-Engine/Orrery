// How long a build takes after a one-file change.

#include "bench/bench.h"
#include "core/platform.h"

#include <cstdlib>
#include <fstream>
#include <iterator>
#include <system_error>

namespace orrery::bench {

namespace disk = std::filesystem;

// The file that's changed, and how many builds the median is taken over.
static const disk::path source = "engine/world/world.cpp";
constexpr int builds = 5;


// Builds what has changed. Its output goes to stderr, as stdout holds only the figures.
static Result<Ok> build() {
    if (std::system("cmake --build --preset dev 1>&2") != 0) {
        return Error{"invalid", "build", "The build failed. Run it through tools/dev.ps1 bench.",
                     "", ""};
    }

    return Ok{};
}


// The seconds each build took, with one more space on the end of the file for each, and the file
// put back as it was afterwards.
static Result<std::vector<double>> timed() {
    std::ifstream in(source, std::ios::binary);
    const std::string original{std::istreambuf_iterator<char>(in),
                               std::istreambuf_iterator<char>()};
    if (!in || original.empty()) {
        return Error{"notFound", platform::spell(source), "The file to change couldn't be read.",
                     "", ""};
    }
    in.close();

    std::vector<double> seconds;
    Result<Ok> outcome = Ok{};

    // Nothing in here returns, so that the file is put back on every way out.
    for (int each = 1; each <= builds && outcome.ok(); each++) {
        outcome = platform::overwrite(source, original + std::string(each, ' '));
        if (!outcome.ok()) {
            break;
        }

        double started = platform::now();
        outcome = build();
        seconds.push_back(platform::now() - started);
    }

    auto restored = platform::overwrite(source, original);
    if (!restored.ok()) {
        return restored.error();
    }
    if (!outcome.ok()) {
        return outcome.error();
    }

    return seconds;
}


// The median of the builds, in seconds.
Result<Figures> rebuild() {
    // The build writes over orrery.exe, which is running this. Windows refuses that, and allows a
    // running program to be renamed. One moved aside by an earlier run can be deleted by now.
    const auto program = built / "orrery.exe", aside = built / "orrery.old.exe";
    std::error_code failed;
    disk::remove(aside, failed);
    disk::rename(program, aside, failed);
    if (failed) {
        return Error{"busy", platform::spell(program),
                     "It couldn't be moved out of the build's way.", "",
                     failed.message()};
    }

    // Untimed. It puts a new program in place and brings the folder up to date.
    auto ready = build();
    if (!ready.ok()) {
        if (!disk::exists(program, failed)) {
            disk::rename(aside, program, failed);
        }
        return ready.error();
    }

    auto seconds = timed();

    // Untimed, so that the folder is left as it was found, after a failure too.
    auto after = build();
    if (!seconds.ok()) {
        return seconds.error();
    }
    if (!after.ok()) {
        return after.error();
    }

    return Figures{{"median", median(std::move(seconds.value()))}};
}

} // namespace orrery::bench
