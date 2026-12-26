// Windows's answers to what platform.h asks.
#include "core/platform.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// After windows.h, whose types they use.
#include <bcrypt.h>
#include <objbase.h>
#include <psapi.h>
#include <shlobj_core.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

// For the names of the picture formats. It's here and not in CMakeLists.txt beside bcrypt, so that
// the one file that uses the Imaging Component also says what it links.
#pragma comment(lib, "windowscodecs.lib")

using Microsoft::WRL::ComPtr;

namespace orrery::platform {

// Bytes for one read of a folder's changes. Over a network Windows refuses more than 64 KB.
constexpr DWORD watchBytes = 64 * 1024;

// The longest path Windows has, in UTF-16 units, its closing zero included.
constexpr DWORD longestPath = 32768;

// Characters in a command line, its ending zero included, which is all Windows takes.
constexpr size_t commandLimit = 32767;

// Bytes of one printed line before it's handed over unfinished, so that output with no newline can't grow for ever.
constexpr size_t lineLimit = 1024 * 1024;

// Bytes of lines kept for somebody to take. Each line counts for its text and for the string that holds it, or empty
// lines would cost nothing and fill the memory.
constexpr size_t keptLimit = 16 * 1024 * 1024;

// Milliseconds a waiting line goes between looks at whether the program has ended with its pipe still held open.
constexpr DWORD glance = 20;

// Milliseconds stop waits for a program to be gone, as Windows can hold on to a dying one.
constexpr DWORD stopLimit = 5000;

// Bytes handed to one WriteFile, whose count is 32 bits.
constexpr size_t writeLimit = 1024 * 1024 * 1024;


std::string spell(const std::filesystem::path& path) {
    const auto& wide = path.native();
    if (wide.empty()) return {};
    // Without WC_ERR_INVALID_CHARS, half of a surrogate pair comes out as U+FFFD.
    auto units = static_cast<int>(wide.size());
    std::string text(WideCharToMultiByte(CP_UTF8, 0, wide.data(), units, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), units, text.data(), static_cast<int>(text.size()), nullptr, nullptr);
    return text;
}

Result<Ok> replace(const std::filesystem::path& from, const std::filesystem::path& to) {
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return Ok{};
    auto failure = GetLastError();

    auto refuse = [&](const char* code, const char* detail) {
        return Error{code, spell(to), detail, "", "Windows error " + std::to_string(failure)};
    };

    // The same two numbers come back when it's the folder of to that's missing, so look for from.
    std::error_code unreadable;
    bool missing = failure == ERROR_FILE_NOT_FOUND || failure == ERROR_PATH_NOT_FOUND;
    if (missing && !std::filesystem::exists(from, unreadable))
        return refuse("notFound", "The new copy of the file has gone, so the old one was left. Save again.");

    if (failure == ERROR_SHARING_VIOLATION || failure == ERROR_ACCESS_DENIED || failure == ERROR_USER_MAPPED_FILE)
        return refuse("busy", "Another program has the file open, or it's read-only. Close it there or clear read-only, then save again.");

    return refuse("invalid", "The file couldn't be saved. Check that the disk has room and the folder is still there, then save again.");
}

Result<Ok> overwrite(const std::filesystem::path& file, std::string_view text, std::string_view ending) {
    auto refuse = [&](const char* detail) {
        auto failure = GetLastError();
        const char* code = "invalid";

        // Not access denied, which a folder in the way gives, and waiting won't move that.
        if (failure == ERROR_SHARING_VIOLATION || failure == ERROR_LOCK_VIOLATION || failure == ERROR_USER_MAPPED_FILE) {
            code = "busy";
            detail = "Another program has the file open. Close it there, then save again.";
        }

        return Error{code, spell(file), detail, "", "Windows error " + std::to_string(failure)};
    };
    const char* unwritten = "The file couldn't be written. Check that the disk has room and the folder takes new files.";

    // The reparse flag opens a link itself and not what it points at. Nothing is emptied on opening,
    // as CREATE_ALWAYS would, since we haven't looked yet.
    HANDLE opened = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (opened == INVALID_HANDLE_VALUE) {
        return refuse(unwritten);
    }
    std::unique_ptr<void, Unlock> held(opened);

    // Asked of the file held open, so nobody can swap another in before the write.
    BY_HANDLE_FILE_INFORMATION about{};
    if (!GetFileInformationByHandle(opened, &about)) {
        return refuse(unwritten);
    }
    if ((about.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 || about.nNumberOfLinks > 1) {
        return Error{"invalid", spell(file),
                     "It's a link or has a second name, so writing it would change a file somewhere else. Delete it.", "", ""};
    }

    // What a killed write left is cut off here.
    if (!SetEndOfFile(opened)) {
        return refuse(unwritten);
    }

    for (std::string_view part : {text, ending}) {
        while (!part.empty()) {
            auto size = static_cast<DWORD>(std::min(part.size(), writeLimit));
            DWORD written = 0;
            if (!WriteFile(opened, part.data(), size, &written, nullptr) || written == 0) {
                return refuse(unwritten);
            }
            part.remove_prefix(written);
        }
    }

    // A full disk may only show as the file is closed.
    if (!CloseHandle(held.release())) {
        return refuse(unwritten);
    }

    return Ok{};
}


// ORRERY_CACHE is asked for in wide letters, as a folder's name can hold ones that the narrow calls
// lose.
Result<std::filesystem::path> cache() {
    // Asked for its length first, which is nothing when it isn't set.
    std::wstring named(GetEnvironmentVariableW(L"ORRERY_CACHE", nullptr, 0), L'\0');
    if (!named.empty()) {
        auto size = static_cast<DWORD>(named.size());
        named.resize(GetEnvironmentVariableW(L"ORRERY_CACHE", named.data(), size));
    }
    // Set to nothing counts as not set.
    if (!named.empty()) {
        return std::filesystem::path(named);
    }

    wchar_t* local = nullptr;
    HRESULT found = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local);
    // Freed whether or not the call worked, as Windows asks.
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> held(local, CoTaskMemFree);
    if (FAILED(found)) {
        return Error{"notFound", "cache",
                     "Windows didn't say where your local application data is. Set ORRERY_CACHE to "
                     "a folder for the cache.",
                     "", "Windows status " + std::to_string(static_cast<uint32_t>(found))};
    }

    return std::filesystem::path(local) / "Orrery" / "cache";
}

// The running program's own path. A path that fills the buffer was cut short, and can be far longer
// than MAX_PATH.
std::filesystem::path executable() {
    std::wstring program(MAX_PATH, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, program.data(), DWORD(program.size()));
    while (length == program.size()) {
        program.resize(program.size() * 2);
        length = GetModuleFileNameW(nullptr, program.data(), DWORD(program.size()));
    }
    program.resize(length);

    return program;
}


uint32_t pid() { return GetCurrentProcessId(); }

bool alive(uint32_t pid) {
    // A wait, because GetExitCodeProcess gives 259 both for a running process and for one that ended with 259.
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process) return GetLastError() == ERROR_ACCESS_DENIED;
    bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
}

uint64_t memory() {
    PROCESS_MEMORY_COUNTERS counters{};
    GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters));
    return counters.WorkingSetSize;
}

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }


bool animated() {
    BOOL on = TRUE;
    if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0)) {
        return true;
    }

    return on != FALSE;
}


double blink() {
    // Windows says INFINITE for a caret that stays lit, and 0 when it can't say. One that stays lit
    // can always be found, so not knowing is told the same way.
    UINT milliseconds = GetCaretBlinkTime();
    if (milliseconds == INFINITE || milliseconds == 0) {
        return 0;
    }

    return milliseconds / 1000.0;
}


Result<Ok> random(std::span<uint8_t> bytes) {
    auto status = BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (status == 0) return Ok{};
    return Error{"invalid", "", "Windows gave no random bytes. Restart the computer, then try again.", "",
                 "Windows status " + std::to_string(status)};
}

void Unlock::operator()(void* file) const { CloseHandle(file); }

Result<Lock> lock(const std::filesystem::path& file) {
    // Sharing nothing is what makes it a lock. The handle isn't inherited, so no child process can keep holding it.
    HANDLE held = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (held != INVALID_HANDLE_VALUE) return Lock(held);

    auto failure = GetLastError();
    auto refuse = [&](const char* code, const char* detail) {
        return Error{code, spell(file), detail, "", "Windows error " + std::to_string(failure)};
    };
    if (failure == ERROR_SHARING_VIOLATION) return refuse("busy", "Another program holds this file.");
    return refuse("invalid", "The file couldn't be opened. Check that the folder is there and you can write to it.");
}

// The path with long names where it had short ones, such as E_KK91~1.JSO. One that has gone is given back as it came.
static std::filesystem::path lengthen(const std::filesystem::path& path) {
    std::wstring found(longestPath, L'\0');
    auto units = GetLongPathNameW(path.c_str(), found.data(), longestPath);
    if (units == 0 || units >= longestPath) return path;

    found.resize(units);
    return found;
}

// The paths from root in a filled buffer. A folder that only had its write time changed is left out, as the hub causes
// that each time it saves a file.
static std::vector<std::filesystem::path> reported(const void* buffer, const std::filesystem::path& root) {
    std::vector<std::filesystem::path> changed;
    auto next = static_cast<const char*>(buffer);

    for (bool more = true; more;) {
        const auto& note = *reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(next);
        // The name has no zero at its end, and its length is in bytes.
        std::filesystem::path name(std::wstring_view(note.FileName, note.FileNameLength / sizeof(wchar_t)));

        std::error_code unreadable;
        bool stamped = note.Action == FILE_ACTION_MODIFIED && std::filesystem::is_directory(root / name, unreadable);
        if (!stamped) {
            // Windows can report either of a file's names, and only a short one has a ~ put there by Windows.
            bool shortened = name.native().find(L'~') != std::wstring::npos;
            changed.push_back(shortened ? lengthen(root / name).lexically_relative(root) : std::move(name));
        }

        more = note.NextEntryOffset != 0;
        next += note.NextEntryOffset;
    }
    return changed;
}

Result<std::unique_ptr<Watcher>> Watcher::open(const std::filesystem::path& root, Tell tell) {
    // Long from the start, so that what lengthen gives back can be compared with it.
    std::unique_ptr<Watcher> watcher(new Watcher(lengthen(root), std::move(tell)));

    auto refuse = [&](DWORD failure) {
        bool missing = failure == ERROR_FILE_NOT_FOUND || failure == ERROR_PATH_NOT_FOUND;
        auto detail = missing ? "The folder to watch isn't there. Check the path."
                              : "This folder can't be watched for changes. Move the project to a folder on this computer's own drive.";
        return Error{missing ? "notFound" : "invalid", spell(root), detail, "", "Windows error " + std::to_string(failure)};
    };

    // Sharing all three leaves whoever owns the folder free to rename or delete it.
    watcher->folder = CreateFileW(root.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (watcher->folder == INVALID_HANDLE_VALUE) return refuse(GetLastError());

    // Both stay set until reset, as GetOverlappedResult needs of the one for the read.
    watcher->done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    watcher->stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    // The watcher's thread makes every read, as Windows cancels a thread's reads when it ends and ours outlives the caller's.
    std::promise<uint32_t> started;
    auto first = started.get_future();
    watcher->thread = std::thread(&Watcher::listen, watcher.get(), std::move(started));
    if (auto failure = first.get()) return refuse(failure);

    return watcher;
}

Watcher::~Watcher() {
    if (thread.joinable()) {
        SetEvent(stop);
        thread.join();
    }

    for (auto handle : {folder, done, stop})
        if (handle && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
}

void Watcher::listen(std::promise<uint32_t> started) {
    // Windows writes into both of these until a read has ended, so nothing leaves this function while one is going.
    std::vector<DWORD> buffer(watchBytes / sizeof(DWORD)); // DWORDs, as the call refuses a buffer that isn't aligned for one
    OVERLAPPED read{};

    // Gives back 0 when the read is under way, and Windows's error when it isn't.
    auto ask = [&]() -> DWORD {
        read = {};
        read.hEvent = done;
        constexpr DWORD noticed =
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_LAST_WRITE;
        bool asked = ReadDirectoryChangesW(folder, buffer.data(), watchBytes, TRUE, noticed, nullptr, &read, nullptr);
        return asked ? ERROR_SUCCESS : GetLastError();
    };

    DWORD failure = ask();
    started.set_value(failure);
    if (failure != ERROR_SUCCESS) return;

    const HANDLE events[] = {stop, done};

    while (failure == ERROR_SUCCESS) {
        DWORD bytes = 0;

        // stop comes first, so it wins when both are set.
        if (WaitForMultipleObjects(2, events, FALSE, INFINITE) != WAIT_OBJECT_0 + 1) {
            CancelIoEx(folder, &read);
            GetOverlappedResult(folder, &read, &bytes, TRUE);
            return;
        }

        failure = GetOverlappedResult(folder, &read, &bytes, FALSE) ? ERROR_SUCCESS : GetLastError();

        // Too much changed at once and Windows threw all of it away, which it says in either of these two ways.
        if (failure == ERROR_NOTIFY_ENUM_DIR || (failure == ERROR_SUCCESS && bytes == 0)) {
            tell({}, true);
            failure = ask();
        } else if (failure == ERROR_SUCCESS) {
            if (auto changed = reported(buffer.data(), root); !changed.empty()) tell(std::move(changed), false);
            failure = ask();
        }
    }

    // The folder can't be read any more, for instance because it or its drive has gone. Say so once and stop.
    ended = true;
    tell({}, true);
}

// COM started on this thread for as long as this lives. It's declared before any COM pointer, so
// that they're all let go before it's undone.
struct Com {
    // A thread already set up the other way says RPC_E_CHANGED_MODE, which is fine to work under.
    HRESULT started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    ~Com() {
        if (SUCCEEDED(started)) {
            CoUninitialize();
        }
    }
};


// Keeps what Windows answered to the call that failed, for the error that follows.
struct Calls {
    HRESULT status = S_OK;

    bool failed(HRESULT answer) {
        status = answer;
        return FAILED(answer);
    }

    std::string said() const { return "Windows status " + std::to_string(status); }
};


// The refusal for a picture with a side over the limit, for reading and for writing.
static Error oversize(uint32_t width, uint32_t height) {
    return {"range", "", "The picture is too large. Make it smaller, then try again.", "at most " + std::to_string(sideLimit) + " a side",
            std::to_string(width) + " by " + std::to_string(height)};
}


// A picture opened as far as its size. Members are let go from the last up, so every COM pointer
// is gone before com is.
struct Reading {
    std::optional<Com> com; // not started until the bytes are a kind we read
    Calls calls;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT width = 0;
    UINT height = 0;
};


// The refusal for a picture Windows gave up on.
static Error unreadable(const Calls& calls) {
    const char* detail = "Windows couldn't read the picture. Save the file again.";
    return {"invalid", "", detail, "", calls.said()};
}


// Opens a PNG's or a JPEG's bytes and reads its size, with no pixels. Gives back what's wrong with
// them, a side over the limit included.
static std::optional<Error> start(std::span<const uint8_t> file, Reading& reading) {
    // Windows takes the length as 32 bits, and a longer file would reach it cut short.
    if (file.size() > std::numeric_limits<DWORD>::max()) {
        return Error{"range", "", "The file is over 4 GB. Save the picture smaller.", "", ""};
    }

    // Asked before Windows sees a byte, as it would hand them to any picture codec installed here,
    // and these can come from anywhere.
    auto kind = format(file);
    if (!kind.ok()) {
        return kind.error();
    }

    reading.com.emplace();

    // Windows only reads through the pointer, though it asks for one it could write to.
    auto bytes = const_cast<BYTE*>(file.data());
    auto length = static_cast<DWORD>(file.size());

    Calls& calls = reading.calls;
    auto& factory = reading.factory;
    auto& stream = reading.stream;
    auto& decoder = reading.decoder;
    auto& frame = reading.frame;
    UINT& width = reading.width;
    UINT& height = reading.height;

    if (calls.failed(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        calls.failed(factory->CreateStream(&stream)) || calls.failed(stream->InitializeFromMemory(bytes, length)) ||
        calls.failed(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        calls.failed(decoder->GetFrame(0, &frame)) || calls.failed(frame->GetSize(&width, &height))) {
        return unreadable(calls);
    }

    // Looked at before anybody makes room for the pixels.
    if (width > sideLimit || height > sideLimit) {
        return oversize(width, height);
    }

    return std::nullopt;
}


// Reads a PNG or a JPEG into RGBA.
Result<Picture> decode(std::span<const uint8_t> file) {
    auto checked = whole(file);
    if (!checked.ok()) {
        return checked.error();
    }

    Reading reading;
    if (auto wrong = start(file, reading)) {
        return *wrong;
    }

    Calls& calls = reading.calls;
    auto& factory = reading.factory;
    auto& frame = reading.frame;
    UINT width = reading.width;
    UINT height = reading.height;

    Picture picture{static_cast<int>(width), static_cast<int>(height), {}};
    picture.pixels.resize(size_t(width) * height * 4);

    // The factory's converter, as WICConvertBitmapSource would have every program load the DLL.
    ComPtr<IWICFormatConverter> converter;
    UINT stride = width * 4;
    auto size = static_cast<UINT>(picture.pixels.size());

    if (calls.failed(factory->CreateFormatConverter(&converter)) ||
        calls.failed(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                           WICBitmapPaletteTypeCustom)) ||
        calls.failed(converter->CopyPixels(nullptr, stride, size, picture.pixels.data()))) {
        return unreadable(calls);
    }

    return picture;
}


// The sides of a picture, from its header.
Result<Sides> measure(std::span<const uint8_t> file) {
    Reading reading;
    if (auto wrong = start(file, reading)) {
        return *wrong;
    }

    return Sides{static_cast<int>(reading.width), static_cast<int>(reading.height)};
}


// Writes a picture as a PNG.
Result<std::vector<uint8_t>> encode(const Picture& picture) {
    if (!filled(picture) || picture.pixels.empty()) {
        return Error{"invalid", "",
                     "There are no pixels to write, or not as many as the size "
                     "says. Fill the picture first.",
                     "", ""};
    }

    if (picture.width > sideLimit || picture.height > sideLimit) {
        return oversize(picture.width, picture.height);
    }

    // The PNG writer takes blue first. Asked for RGBA it changes the format without failing, and
    // red and blue come back swapped.
    auto pixels = picture.pixels;
    for (size_t start = 0; start < pixels.size(); start += 4) {
        std::swap(pixels[start], pixels[start + 2]);
    }

    Com com;
    Calls calls;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;

    auto unwritten = [&] {
        return Error{"invalid", "",
                     "Windows couldn't write the picture. Free some memory, then "
                     "try again.",
                     "", calls.said()};
    };

    auto width = static_cast<UINT>(picture.width);
    auto height = static_cast<UINT>(picture.height);

    if (calls.failed(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        calls.failed(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) ||
        calls.failed(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
        calls.failed(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        calls.failed(encoder->CreateNewFrame(&frame, nullptr)) || calls.failed(frame->Initialize(nullptr)) ||
        calls.failed(frame->SetSize(width, height)) || calls.failed(frame->SetPixelFormat(&format))) {
        return unwritten();
    }

    // SetPixelFormat succeeds when it has picked another format, so look at what it handed back.
    if (!IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)) {
        return unwritten();
    }

    auto size = static_cast<UINT>(pixels.size());
    STATSTG written{};

    if (calls.failed(frame->WritePixels(height, width * 4, size, pixels.data())) || calls.failed(frame->Commit()) ||
        calls.failed(encoder->Commit()) || calls.failed(stream->Stat(&written, STATFLAG_NONAME)) ||
        calls.failed(stream->Seek({}, STREAM_SEEK_SET, nullptr))) {
        return unwritten();
    }

    std::vector<uint8_t> file(written.cbSize.LowPart);
    ULONG read = 0;

    if (calls.failed(stream->Read(file.data(), static_cast<ULONG>(file.size()), &read)) || read != file.size()) {
        return unwritten();
    }

    return file;
}


// A handle that's closed when it goes, by the same call that lets go of a lock.
using Handle = std::unique_ptr<void, Unlock>;


// Seconds as Windows' milliseconds, rounded up. Never INFINITE, and nothing for zero or less.
static DWORD milliseconds(double seconds) {
    if (!(seconds > 0)) {
        return 0;
    }

    return static_cast<DWORD>(std::min(std::ceil(seconds * 1000), static_cast<double>(INFINITE - 1)));
}


// Adds one argument to a command line, quoted so that the program splits it off exactly as it is. A backslash is only
// special before a quote, so a run of them is doubled there and before the closing quote.
static void quote(std::wstring& command, std::wstring_view argument) {
    command += L" \"";
    size_t slashes = 0;

    for (wchar_t each : argument) {
        if (each == L'"') {
            command.append(slashes + 1, L'\\');
        }

        slashes = each == L'\\' ? slashes + 1 : 0;
        command += each;
    }

    command.append(slashes, L'\\');
    command += L'"';
}


// A started program, and the thread that reads what it prints.
struct Program::Running {
    Handle process;
    Handle job;
    Handle pipe;
    uint32_t pid = 0;
    bool left = false;

    std::mutex mutex;
    std::condition_variable printed;
    std::deque<std::string> lines;
    std::string unfinished; // the line still being printed: the reader's, then finish's once it's gone
    size_t kept = 0;
    size_t dropped = 0; // lines thrown away since line last said so
    bool ended = false;

    std::atomic<bool> over = false;
    std::thread reader;

    ~Running() {
        // The thread is the last thing start makes, so without it there may be no program to stop.
        if (!reader.joinable()) {
            return;
        }

        if (!left) {
            stop();
        }

        finish();
        reader.join();
    }

    void stop() {
        TerminateJobObject(job.get(), 1);
        WaitForSingleObject(process.get(), stopLimit);
    }

    // Stops the reader, though something still holds the other end of the pipe, and reads what's in it. A cancel does
    // nothing unless the thread is inside ReadFile, so it's asked until the thread has gone. The emptying is done here,
    // on the caller's thread, where no cancel can land on it.
    void finish() {
        over = true;
        while (WaitForSingleObject(reader.native_handle(), 1) == WAIT_TIMEOUT) {
            CancelSynchronousIo(reader.native_handle());
        }

        // The thread got there itself when the pipe broke.
        if (ended) {
            return;
        }

        // Only what's there now, as whatever still holds the pipe may print for ever.
        DWORD waiting = 0;
        PeekNamedPipe(pipe.get(), nullptr, 0, nullptr, &waiting, nullptr);

        char bytes[4096];
        DWORD count = 0;
        while (waiting > 0 && ReadFile(pipe.get(), bytes, std::min<DWORD>(waiting, sizeof(bytes)), &count, nullptr)) {
            split({bytes, count});
            waiting -= count;
        }

        end();
    }

    // Puts by what's left of the last line, and says there'll be no more.
    void end() {
        if (!unfinished.empty()) {
            keep(std::move(unfinished));
        }

        std::lock_guard held(mutex);
        ended = true;
        printed.notify_all();
    }

    // Puts a line by for line to take, dropping the oldest when there's too much.
    void keep(std::string line) {
        std::lock_guard held(mutex);
        kept += line.size() + sizeof(std::string);
        lines.push_back(std::move(line));

        while (kept > keptLimit) {
            kept -= lines.front().size() + sizeof(std::string);
            lines.pop_front();
            dropped++;
        }

        printed.notify_all();
    }

    // Adds what was read to the unfinished line, and keeps each line that it ends.
    void split(std::string_view text) {
        while (!text.empty()) {
            auto end = text.find('\n');
            unfinished += text.substr(0, end);

            while (unfinished.size() > lineLimit) {
                keep(unfinished.substr(0, lineLimit));
                unfinished.erase(0, lineLimit);
            }

            if (end == std::string_view::npos) {
                return;
            }

            if (unfinished.ends_with('\r')) {
                unfinished.pop_back();
            }

            keep(std::move(unfinished));
            unfinished.clear();
            text.remove_prefix(end + 1);
        }
    }

    // The reader thread. It reads all the time, as a program whose pipe is full stops at its next print.
    void read() {
        char bytes[4096];
        DWORD count = 0;

        while (!over) {
            if (ReadFile(pipe.get(), bytes, sizeof(bytes), &count, nullptr)) {
                split({bytes, count});
            } else if (GetLastError() != ERROR_OPERATION_ABORTED) {
                break;
            }
        }

        // Told to stop, it leaves the rest to finish.
        if (!over) {
            end();
        }
    }
};


// Starts a program that inherits one handle of ours, inside a job that ends it if we go.
Result<Program> Program::start(const std::filesystem::path& file, const std::vector<std::string>& arguments) {
    auto refuse = [&](const char* code, const char* detail, std::string got = "") {
        return Error{code, spell(file), detail, "", std::move(got)};
    };

    std::error_code unreadable;
    if (!std::filesystem::exists(file, unreadable)) {
        return refuse("notFound", "There's no program there. Build it, or check the path.");
    }

    // A .bat or .cmd file is run by cmd.exe, which can run part of an argument as a command.
    if (CompareStringOrdinal(file.extension().c_str(), -1, L".exe", -1, TRUE) != CSTR_EQUAL) {
        return refuse("invalid", "Only an .exe can be started. Name the program's .exe file.");
    }

    std::wstring command = L"\"" + file.native() + L"\"";

    for (const auto& argument : arguments) {
        std::wstring wide;

        if (!argument.empty()) {
            auto size = static_cast<int>(argument.size());
            auto units = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, argument.data(), size, nullptr, 0);
            if (units == 0 || argument.find('\0') != std::string::npos) {
                return refuse("invalid", "An argument isn't UTF-8 text, or has a zero byte in it. Send it as text.");
            }

            wide.resize(units);
            MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, argument.data(), size, wide.data(), units);
        }

        quote(command, wide);
    }

    // The ending zero needs a place too.
    if (command.size() >= commandLimit) {
        return refuse("range", "The arguments are too long for Windows. Send less, or put it in a file.",
                      std::to_string(command.size()) + " characters");
    }

    auto unstarted = [&](DWORD failure) {
        return refuse("invalid", "Windows couldn't start the program. Check that it's a program for this computer, or build it again.",
                      "Windows error " + std::to_string(failure));
    };

    auto running = std::make_unique<Running>();

    HANDLE ours = nullptr;
    HANDLE theirs = nullptr;
    if (!CreatePipe(&ours, &theirs, nullptr, 0)) {
        return unstarted(GetLastError());
    }

    running->pipe.reset(ours);
    Handle output(theirs);
    running->job.reset(CreateJobObjectW(nullptr, nullptr));

    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

    if (!running->job || !SetInformationJobObject(running->job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)) ||
        !SetHandleInformation(theirs, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)) {
        return unstarted(GetLastError());
    }

    // The first call only says how much room a list of two takes.
    SIZE_T room = 0;
    InitializeProcThreadAttributeList(nullptr, 2, 0, &room);
    std::vector<std::byte> buffer(room);
    auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
    if (!InitializeProcThreadAttributeList(attributes, 2, 0, &room)) {
        return unstarted(GetLastError());
    }

    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdOutput = theirs;
    startup.StartupInfo.hStdError = theirs;
    startup.lpAttributeList = attributes;

    // The list keeps pointers to these two until it's deleted. Being in the job from its first moment, the program can't
    // start anything outside it.
    HANDLE job = running->job.get();
    PROCESS_INFORMATION process{};

    bool created = UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &theirs, sizeof(theirs), nullptr, nullptr) &&
                   UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_JOB_LIST, &job, sizeof(job), nullptr, nullptr) &&
                   CreateProcessW(file.c_str(), command.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW,
                                  nullptr, nullptr, &startup.StartupInfo, &process);
    DWORD failure = GetLastError();
    DeleteProcThreadAttributeList(attributes);

    if (!created) {
        return unstarted(failure);
    }

    CloseHandle(process.hThread);
    running->process.reset(process.hProcess);
    running->pid = process.dwProcessId;

    // Closed here so that the pipe breaks once the program's end of it has gone.
    output.reset();
    running->reader = std::thread(&Running::read, running.get());

    return Program(std::move(running));
}


Program::Program(std::unique_ptr<Running> running) : running(std::move(running)) {}
Program::Program(Program&&) noexcept = default;
Program& Program::operator=(Program&&) noexcept = default;
Program::~Program() = default;


// Takes the oldest line kept, waiting for one while the program runs.
std::optional<std::string> Program::line(double seconds) {
    double deadline = now() + seconds;
    std::unique_lock held(running->mutex);

    for (;;) {
        // Once the program has ended, the rest is read before any more is handed over, so that what was dropped is
        // counted in full. Something it started may hold the pipe open, and then the reader wouldn't hear of the end.
        if (!running->ended && WaitForSingleObject(running->process.get(), 0) == WAIT_OBJECT_0) {
            held.unlock();
            running->finish();
            held.lock();
        }

        // Before the oldest line still kept, which is where the dropped ones were.
        if (running->dropped > 0) {
            auto count = std::to_string(std::exchange(running->dropped, 0));
            return "[" + count + " lines were dropped here, as nobody took them in time]";
        }

        if (!running->lines.empty()) {
            auto line = std::move(running->lines.front());
            running->lines.pop_front();
            running->kept -= line.size() + sizeof(std::string);
            return line;
        }

        if (running->ended) {
            return std::nullopt;
        }

        DWORD remaining = milliseconds(deadline - now());
        if (remaining == 0) {
            return std::nullopt;
        }

        running->printed.wait_for(held, std::chrono::milliseconds(std::min(remaining, glance)));
    }
}


// Gives the exit code once the program has ended.
std::optional<int> Program::wait(double seconds) {
    // A wait before the exit code, for the reason in alive.
    if (WaitForSingleObject(running->process.get(), milliseconds(seconds)) != WAIT_OBJECT_0) {
        return std::nullopt;
    }

    DWORD code = 0;
    GetExitCodeProcess(running->process.get(), &code);
    return static_cast<int>(code);
}


void Program::stop() { running->stop(); }


// Takes the limit off the job, so that closing it ends nothing.
void Program::leave() {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    SetInformationJobObject(running->job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    running->left = true;
}


uint32_t Program::pid() const { return running->pid; }


} // namespace orrery::platform
