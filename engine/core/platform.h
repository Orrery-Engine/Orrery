#pragma once

#include "core/error.h"
#include "core/picture.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// What the engine asks the operating system for. Each system gets one file that answers, and windows.cpp is the first.
namespace orrery::platform {

// A path as UTF-8, for an Error or for reading a name. Windows allows names that aren't valid Unicode, and what can't be
// spelled comes out as U+FFFD. It never throws, as path's own conversions do.
std::string spell(const std::filesystem::path& path);

// Moves from over to in one step, so that whoever reads to finds the old file or the new one. path in a refusal is to,
// and the code is notFound when from isn't there, busy when to is open elsewhere or read-only, and invalid otherwise.
Result<Ok> replace(const std::filesystem::path& from, const std::filesystem::path& to);

// Writes the whole of a file, making it when it isn't there. invalid, with nothing written, when it
// is a link or has a second name, as the bytes would land somewhere else. path in a refusal is file.
Result<Ok> overwrite(const std::filesystem::path& file, std::string_view text);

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

// Reads a PNG or a JPEG. invalid for bytes that are neither or stop short, and for a PNG damaged
// where its picture is, range for a side over sideLimit. path in a refusal is empty, as only the
// caller knows where the bytes came from.
Result<Picture> decode(std::span<const uint8_t> file);

// Writes a PNG. invalid for a picture with no pixels or not filled, range for a side over
// sideLimit.
Result<std::vector<uint8_t>> encode(const Picture& picture);

// A program this one started, with no console window, though it can open windows of its own. It inherits nothing of ours
// but the pipe it prints to, errors and all, and it reads nothing. It and whatever it started are ended when this goes,
// and when we end without tidying up, unless it was left. One thread at a time uses it.
class Program {
public:
    // file is an .exe, and is never looked for on PATH. Each argument arrives as it is here, as UTF-8. path in a refusal
    // is the file. notFound when it isn't there, range when the arguments are too long for Windows, and invalid for any
    // other kind of file or an argument that can't arrive as sent.
    static Result<Program> start(const std::filesystem::path& file, const std::vector<std::string>& arguments);

    Program(Program&&) noexcept;
    Program& operator=(Program&&) noexcept;
    ~Program();

    // The next line it prints, without its newline, or none when the time is up or it has ended and all it printed has
    // been taken. What it prints as an error comes in the same lines, mixed in with the rest. A line that passes 1 MB
    // comes in pieces. Lines nobody takes are kept up to 16 MB, then the oldest are dropped, and one line of ours comes
    // in their place: [1234 lines were dropped here, as nobody took them in time]. The number is those dropped since it
    // was last said.
    std::optional<std::string> line(double seconds);

    std::optional<int> wait(double seconds); // its exit code, or none while it still runs
    void stop();                             // ends it at once, with exit code 1
    void leave();                            // it runs on after this goes, and what it prints then is lost
    uint32_t pid() const;

private:
    // Apart, as the thread that reads points at it while this may be moved.
    struct Running;
    explicit Program(std::unique_ptr<Running> running);
    std::unique_ptr<Running> running;
};

} // namespace orrery::platform
