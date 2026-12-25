#pragma once

#include "core/error.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

// Files every workspace on this machine shares. An entry is written once and read many times.
class Cache {
public:
    explicit Cache(std::filesystem::path folder);

    // The bytes kept under a key. notFound when there's no whole entry, busy when it can't be
    // opened, invalid for a key that key() wouldn't write.
    Result<std::vector<uint8_t>> find(std::string_view key) const;

    Result<Ok> keep(std::string_view key, std::span<const uint8_t> bytes);

private:
    std::filesystem::path folder;
};

// The name an entry is kept under, from what kind of thing it is, the version of whatever makes it
// and the bytes it's made from. It can be used as a file's name.
std::string key(std::string_view kind, std::string_view version, std::span<const uint8_t> source);

} // namespace orrery
