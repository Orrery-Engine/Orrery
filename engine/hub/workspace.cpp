#include "hub/workspace.h"

#include "core/json.h"
#include "project/links.h"

#include <chrono>
#include <fstream>
#include <limits>
#include <system_error>
#include <thread>

namespace orrery {

namespace disk = std::filesystem;

static const disk::path folder = ".orrery";
static const disk::path file = folder / "hub.json";
// How Error spells it, from the root and with a forward slash.
static const char* const spelled = ".orrery/hub.json";

// In s. A program reading hub.json has it open for far less, and Windows won't swap or delete it meanwhile.
constexpr double patience = 1.0;
// In bytes. An address is under 100, and anything longer is some other file.
constexpr size_t addressLimit = 1024;

Result<platform::Lock> claim(const disk::path& workspace) {
    // Asked before the folder is made, as create_directory says yes to a junction and lock follows a file link.
    auto clear = unlinked(workspace, folder / "lock");
    if (!clear.ok()) return clear.error();
    std::error_code failed;
    disk::create_directory(workspace / folder, failed);
    if (failed) return Error{"invalid", ".orrery", "The folder couldn't be made. Check that you can write to the project.", "", ""};
    return platform::lock(workspace / folder / "lock");
}

Result<Address> Address::read(const disk::path& workspace) {
    auto clear = unlinked(workspace, file);
    if (!clear.ok()) return clear.error();
    std::ifstream in(workspace / file, std::ios::binary);
    if (!in) {
        std::error_code failed;
        if (!disk::exists(workspace / file, failed)) return Error{"notFound", spelled, "No hub has said where it is.", "", ""};
        return Error{"busy", spelled, "The file couldn't be opened. Try again.", "", ""};
    }

    std::string text(addressLimit, '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<size_t>(in.gcount()));

    auto parsed = parse(text);
    if (parsed.ok()) {
        const Json& said = parsed.value();
        auto pid = said["pid"].asInt(), port = said["port"].asInt();
        const auto& token = said["token"].asText();
        if (pid > 0 && pid <= std::numeric_limits<uint32_t>::max() && port > 0 && port <= 65535 && token.size() == 32)
            return Address{static_cast<uint32_t>(pid), static_cast<int>(port), token};
    }
    // parse's own error isn't passed on, as it can quote the text and the token is in it.
    return Error{"invalid", spelled, "The file doesn't say where a hub is. Start orrery-hub to replace it.", "", ""};
}

Result<Ok> Address::write(const disk::path& workspace) const {
    auto clear = unlinked(workspace, file);
    if (!clear.ok()) return clear.error();
    auto target = workspace / file, temporary = target;
    temporary += ".tmp";
    auto written = platform::overwrite(temporary, orrery::write(Json::Map{{"pid", pid}, {"port", port}, {"token", token}}));
    if (!written.ok()) {
        // overwrite spells the path from the drive down, and it's the temporary file that wants deleting.
        auto refusal = written.error();
        refusal.path = std::string(spelled) + ".tmp";
        return refusal;
    }

    auto deadline = platform::now() + patience;
    auto swapped = platform::replace(temporary, target);
    while (!swapped.ok() && swapped.error().code == "busy" && platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        swapped = platform::replace(temporary, target);
    }
    return swapped;
}

Result<Ok> Address::remove(const disk::path& workspace) {
    auto clear = unlinked(workspace, file);
    if (!clear.ok()) return clear.error();
    auto deadline = platform::now() + patience;
    std::error_code failed;
    disk::remove(workspace / file, failed);
    while (failed && platform::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        disk::remove(workspace / file, failed);
    }
    if (failed) return Error{"busy", spelled, "The file couldn't be deleted. Close whatever has it open, then delete it.", "", ""};
    return Ok{};
}

} // namespace orrery
