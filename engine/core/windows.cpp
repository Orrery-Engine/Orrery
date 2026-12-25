// Windows's answers to what platform.h asks.
#include "core/platform.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// After windows.h, whose types they use.
#include <bcrypt.h>
#include <objbase.h>
#include <psapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <chrono>
#include <limits>
#include <string>
#include <system_error>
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


// Reads a PNG or a JPEG into RGBA.
Result<Picture> decode(std::span<const uint8_t> file) {
    // Windows takes the length as 32 bits, and a longer file would reach it cut short.
    if (file.size() > std::numeric_limits<DWORD>::max()) {
        return Error{"range", "", "The file is over 4 GB. Save the picture smaller.", "", ""};
    }

    if (!whole(file)) {
        return Error{"invalid", "", "This isn't a whole PNG or JPEG. Copy or save the file again.", "", ""};
    }

    Com com;
    Calls calls;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    UINT width = 0;
    UINT height = 0;

    auto unreadable = [&] { return Error{"invalid", "", "Windows couldn't read the picture. Save the file again.", "", calls.said()}; };

    // Windows only reads through the pointer, though it asks for one it could write to.
    auto bytes = const_cast<BYTE*>(file.data());
    auto length = static_cast<DWORD>(file.size());

    if (calls.failed(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        calls.failed(factory->CreateStream(&stream)) || calls.failed(stream->InitializeFromMemory(bytes, length)) ||
        calls.failed(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        calls.failed(decoder->GetFrame(0, &frame)) || calls.failed(frame->GetSize(&width, &height))) {
        return unreadable();
    }

    // Looked at before there's room made for the pixels.
    if (width > sideLimit || height > sideLimit) {
        return oversize(width, height);
    }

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
        return unreadable();
    }

    return picture;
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

} // namespace orrery::platform
