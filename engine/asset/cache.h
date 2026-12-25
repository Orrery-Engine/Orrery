#pragma once

#include "core/error.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace orrery {

// Files every workspace on this machine shares, one for each key. Keeping different bytes under a
// key replaces what was there.
class Cache {
public:
    explicit Cache(std::filesystem::path folder);

    // The bytes kept under a key. notFound when there's no whole entry, busy when it can't be
    // opened, invalid for a key that key() wouldn't write.
    Result<std::vector<uint8_t>> find(std::string_view key) const;

    // Keeps bytes under a key. An entry that already holds exactly these is left alone and that's
    // ok, even while somebody reads it. Anything else there, whole or damaged, is replaced. While a
    // reader holds it, or it's read-only, replacing is tried again for a short while and then gives
    // back busy, with the old entry as it was. invalid for a key that key() wouldn't write, or when
    // the entry can't be written. notFound when the new copy goes missing before it's swapped in.
    Result<Ok> keep(std::string_view key, std::span<const uint8_t> bytes);

private:
    std::filesystem::path folder;
};

// The name an entry is kept under, from what kind of thing it is, the version of whatever makes it
// and the bytes it's made from. It can be used as a file's name.
std::string key(std::string_view kind, std::string_view version, std::span<const uint8_t> source);

} // namespace orrery
