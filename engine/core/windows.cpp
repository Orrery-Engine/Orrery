#include "core/platform.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// After windows.h, whose types they use.
#include <bcrypt.h>
#include <psapi.h>

#include <chrono>
#include <string>
#include <system_error>

namespace orrery::platform {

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

uint32_t pid() {
    return GetCurrentProcessId();
}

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

double now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

Result<Ok> random(std::span<uint8_t> bytes) {
    auto status = BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (status == 0) return Ok{};
    return Error{"invalid", "", "Windows gave no random bytes. Restart the computer, then try again.", "",
                 "Windows status " + std::to_string(status)};
}

void Unlock::operator()(void* file) const {
    CloseHandle(file);
}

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

} // namespace orrery::platform
