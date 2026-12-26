// How long a shader saved while a game runs takes to be drawn with.

#include "bench/bench.h"
#include "bench/room.h"
#include "bench/scene.h"
#include "core/json.h"
#include "core/platform.h"

#include <chrono>
#include <fstream>
#include <iterator>
#include <system_error>
#include <thread>

namespace orrery::bench {

namespace disk = std::filesystem;

// The saves that are timed.
constexpr int saves = 10;
// In s, the wait before a save, and how much longer each is than the one before. The runner looks
// every 250 ms, and the ten steps walk the saves across the time between two looks.
constexpr double rest = 0.5;
constexpr double step = 0.025;
// The ticks the runner is given, ten minutes of them at 60 a second. It's ended long before.
constexpr int ticks = 36000;
// In s, how long the runner gets to open its card and draw a first saved shader, and any later one.
constexpr double openLimit = 60;
constexpr double drawLimit = 20;
// In s, how long it prints nothing before it's taken to have said all it will. That's eight looks.
constexpr double silence = 2;


// The ms in a line that says a saved shader was drawn with, and an Error for any other line.
static Result<double> drawn(const std::string& line) {
    auto read = parse(line);
    if (!read.ok() || !(read.value()["reload"] == Json(true))) {
        return Error{"invalid", "orrery-run", "The runner didn't draw the saved shader.", "", line};
    }

    return read.value()["ms"].asNumber();
}


// Saves until the runner draws one, as it says nothing when its card is open, and then waits for it
// to go quiet.
static Result<Ok> ready(platform::Program& runner, const disk::path& file, const std::string& source) {
    const double deadline = platform::now() + openLimit;
    std::optional<std::string> line;

    for (int each = 0; !line && !runner.wait(0) && platform::now() < deadline; each++) {
        auto saved = platform::overwrite(file, source, "// ready " + std::to_string(each) + "\n");
        if (!saved.ok()) {
            return saved.error();
        }

        line = runner.line(silence);
    }

    if (!line) {
        return Error{"busy", "orrery-run", "The runner drew no saved shader.", "", ""};
    }

    // What it says when it can't run takes several lines, and the first alone says too little.
    auto first = drawn(*line);
    if (!first.ok()) {
        Error error = first.error();
        while (auto more = runner.line(silence)) {
            error.got += "\n" + *more;
        }
        return error;
    }

    while (runner.line(silence)) {
    }

    return Ok{};
}


// The median of the reloads, as the runner timed them and as somebody saving would wait.
Result<Figures> shaderReload() {
    Scratch scratch;
    const auto folder = scratch.folder / "shaders";
    std::error_code failed;
    disk::create_directories(scratch.folder, failed);
    disk::copy("shaders", folder, disk::copy_options::recursive, failed);
    if (failed) {
        return Error{"invalid", "shaders", "The shaders couldn't be copied.", "", failed.message()};
    }

    room::Variable cache(L"ORRERY_CACHE", scratch.folder / "cache");
    room::Variable shaders(L"ORRERY_SHADERS", folder);

    const auto file = folder / "surface.slang";
    std::ifstream in(file, std::ios::binary);
    const std::string source{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (!in || source.empty()) {
        return Error{"notFound", platform::spell(file), "The shader to change couldn't be read.", "", ""};
    }
    in.close();

    auto runner = room::start({"ticks=" + std::to_string(ticks), "pace=real", "reload"});
    if (!runner.ok()) {
        return runner.error();
    }

    auto opened = ready(*runner.value(), file, source);
    if (!opened.ok()) {
        return opened.error();
    }

    std::vector<double> reloads, waits;

    for (int each = 0; each < saves; each++) {
        std::this_thread::sleep_for(std::chrono::duration<double>(rest + each * step));

        // Bytes the new cache has never held, so that each one is compiled.
        double saving = platform::now();
        auto saved = platform::overwrite(file, source, "// save " + std::to_string(each) + "\n");
        if (!saved.ok()) {
            return saved.error();
        }

        auto line = runner.value()->line(drawLimit);
        double came = platform::now();
        if (!line) {
            return Error{"busy", "orrery-run", "No line came for a saved shader.", "", ""};
        }

        auto ms = drawn(*line);
        if (!ms.ok()) {
            return ms.error();
        }

        reloads.push_back(ms.value());
        waits.push_back((came - saving) * 1000);
    }

    if (runner.value()->wait(0)) {
        return Error{"invalid", "orrery-run", "The runner ended while its shaders were being saved.", "", ""};
    }

    return Figures{{"median", median(std::move(reloads))}, {"saved", median(std::move(waits))}};
}

} // namespace orrery::bench
