#pragma once

#include "core/error.h"
#include "core/picture.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <vector>

// What the engine asks the operating system for. Each system gets one file that answers, and windows.cpp is the first.
namespace orrery::platform {

// A path as UTF-8, for an Error or for reading a name. Windows allows names that aren't valid Unicode, and what can't be
// spelled comes out as U+FFFD. It never throws, as path's own conversions do.
std::string spell(const std::filesystem::path& path);

// Moves from over to in one step, so that whoever reads to finds the old file or the new one. path in a refusal is to,
// and the code is notFound when from isn't there, busy when to is open elsewhere or read-only, and invalid otherwise.
Result<Ok> replace(const std::filesystem::path& from, const std::filesystem::path& to);

uint32_t pid();
bool alive(uint32_t pid); // true too for a process this one isn't allowed to open
uint64_t memory();        // this process's working set, in bytes
double now();             // seconds on a monotonic clock

// Fills bytes from the system's secure generator, for what nobody may guess. Random in core/random.h is for replays.
Result<Ok> random(std::span<uint8_t> bytes);

// A file held so that nobody else can open it. The system lets go when the process ends, however it ends.
struct Unlock {
    void operator()(void* file) const;
};
using Lock = std::unique_ptr<void, Unlock>;
// Makes the file when it isn't there, and leaves it there. busy when somebody else has it.
Result<Lock> lock(const std::filesystem::path& file);

// A folder and everything under it, watched for changes until this is let go.
class Watcher {
public:
    // changed holds paths from the folder, and one can come more than once. lost says that changes went by which can't be
    // listed, so the whole folder has to be read again.
    using Tell = std::function<void(std::vector<std::filesystem::path> changed, bool lost)>;

    // Nothing changed after this returns is missed. notFound when the folder isn't there, invalid when it can't be watched.
    // tell runs on the watcher's own thread, and later changes wait while it does. It mustn't throw or let the watcher go.
    static Result<std::unique_ptr<Watcher>> open(const std::filesystem::path& root, Tell tell);

    // Waits for a tell that's running to return, and none is called afterwards.
    ~Watcher();

    Watcher(const Watcher&) = delete;
    Watcher& operator=(const Watcher&) = delete;

    // False once the folder can't be read any more, which is set before the last tell.
    bool listening() const { return !ended; }

private:
    Watcher(std::filesystem::path root, Tell tell) : root(std::move(root)), tell(std::move(tell)) {}

    // The thread's whole life. started gets Windows's answer to the first read, which is 0 when it's under way.
    void listen(std::promise<uint32_t> started);

    std::filesystem::path root;
    Tell tell;
    // Windows handles. done is set when a read ends, and stop when the watcher is being let go.
    void* folder = nullptr;
    void* done = nullptr;
    void* stop = nullptr;
    std::thread thread;
    std::atomic<bool> ended = false;
};

// Reads a PNG or a JPEG. invalid for bytes that are neither or stop short, range for a side over
// sideLimit. path in a refusal is empty, as only the caller knows where the bytes came from.
Result<Picture> decode(std::span<const uint8_t> file);

// Writes a PNG. invalid for a picture with no pixels or not filled, range for a side over
// sideLimit.
Result<std::vector<uint8_t>> encode(const Picture& picture);

} // namespace orrery::platform
