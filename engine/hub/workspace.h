#pragma once

#include "core/error.h"
#include "core/platform.h"

#include <cstdint>
#include <filesystem>
#include <string>

// How programs share a workspace, through two files in its .orrery folder. The lock decides who may change the project, and
// hub.json only says where a running hub is.
namespace orrery {

// Whoever writes to a project holds this first, a hub for as long as it runs, and lets go of it last. busy when somebody
// else has it, and invalid when there's a link or a junction on the way to the lock.
Result<platform::Lock> claim(const std::filesystem::path& workspace);

// hub.json. The token lets its holder change the project, so it goes nowhere else: not to a log or into an Error.
// read, write and remove are invalid when there's a link or a junction on the way to it, and write also when hub.json.tmp
// is a link or has a second name.
struct Address {
    uint32_t pid = 0;
    int port = 0;
    std::string token; // 32 characters

    // notFound when there's no file, busy when it can't be opened just now and invalid when it doesn't hold an address.
    static Result<Address> read(const std::filesystem::path& workspace);
    // A reader sees the whole file or the one before. Only for whoever holds the claim, as remove is.
    Result<Ok> write(const std::filesystem::path& workspace) const;
    static Result<Ok> remove(const std::filesystem::path& workspace); // fine when there's none
};

} // namespace orrery
