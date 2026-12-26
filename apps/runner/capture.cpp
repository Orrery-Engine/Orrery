// Takes a run's captures, and writes each one beside its file and swaps it in, so that a reader
// finds a whole picture or the one before.

#include "capture.h"

#include "core/platform.h"
#include "describe/builtin.h"

#include <chrono>
#include <cmath>
#include <span>
#include <system_error>
#include <thread>

namespace orrery::runner {

// In s, how long a swap is tried again for while somebody reads the old picture.
constexpr double patience = 1;


Result<View> through(const World& world, const std::string& camera) {
    std::vector<Id> found;
    for (Id id : world.holding<Camera>()) {
        if (id.text() == camera) {
            return view(world, id);
        }
        if (world.name(id) == camera) {
            found.push_back(id);
        }
    }

    if (found.size() > 1) {
        return Error{"invalid", "camera", "More than one camera has that name. Use the camera's ID.", "a camera's ID", camera};
    }
    if (found.size() == 1) {
        return view(world, found.front());
    }

    // No camera goes by it. view says of an object that does that it has no camera.
    if (auto id = Id::parse(camera); id.ok() && world.has(id.value())) {
        return view(world, id.value());
    }
    for (Id id : world.all()) {
        if (world.name(id) == camera) {
            return view(world, id);
        }
    }

    return Error{"notFound", "camera", "No object has that name or ID. It may have been deleted.", "", camera};
}


// Writes the bytes beside the file and swaps them in. The process ID keeps two runners sent to one
// file from writing over each other's half.
static Result<Ok> swapIn(const std::filesystem::path& file, std::span<const uint8_t> bytes) {
    auto half = file;
    half += "." + std::to_string(platform::pid()) + ".tmp";

    auto written = platform::overwrite(half, {reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    if (written.ok()) {
        const double deadline = platform::now() + patience;
        written = platform::replace(half, file);
        while (!written.ok() && written.error().code == "busy" && platform::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            written = platform::replace(half, file);
        }
    }
    if (written.ok()) {
        return Ok{};
    }

    std::error_code ignored;
    std::filesystem::remove(half, ignored);

    Error error = written.error();
    error.path = platform::spell(file);
    return error;
}


Result<Ok> Captures::check(const World& world) const {
    auto seen = through(world, shots.camera);
    if (!seen.ok()) {
        return seen.error();
    }

    return Ok{};
}


Result<Ok> Captures::take(const World& world, uint64_t tick) {
    if (!shots.ticks.contains(tick)) {
        return Ok{};
    }
    const double due = platform::now();

    // Looked up each time, as a linked run's camera can be deleted, and before the card is opened.
    auto seen = through(world, shots.camera);
    if (!seen.ok()) {
        return seen.error();
    }

    if (!card.renderer) {
        auto opened = card.open(project, migrations);
        if (!opened.ok()) {
            return opened.error();
        }
    }

    card.refresh(world);
    auto picture = card.renderer->capture(seen.value(), shots.width, shots.height);
    if (!picture.ok()) {
        return picture.error();
    }
    const double drawn = (platform::now() - due) * 1000;

    auto png = platform::encode(picture.value());
    if (!png.ok()) {
        return png.error();
    }

    auto file = shots.file;
    if (shots.ticks.size() > 1) {
        auto name = shots.file.stem();
        name += "-" + std::to_string(tick) + ".png";
        file.replace_filename(name);
    }

    auto written = swapIn(file, png.value());
    if (!written.ok()) {
        return written.error();
    }

    const auto ms = std::llround((platform::now() - due) * 1000);
    taken.push_back({file, tick, drawn, ms});
    return Ok{};
}


void Captures::tell(Json& said) const {
    Json::List captures;
    for (const auto& each : taken) {
        captures.push_back(Json::Map{{"file", platform::spell(each.file)}, {"tick", each.tick}, {"drawn", each.drawn}, {"ms", each.ms}});
    }

    Json::List faults;
    if (card.renderer) {
        said["gpu"] = card.renderer->gpu().name;
        for (const auto& fault : card.renderer->faults()) {
            faults.push_back(Json::Map{{"code", fault.code}, {"path", fault.path}, {"detail", fault.detail}});
        }
    }

    said["captures"] = std::move(captures);
    said["faults"] = std::move(faults);
}

} // namespace orrery::runner
