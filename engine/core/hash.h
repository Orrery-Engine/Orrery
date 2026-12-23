#pragma once

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace orrery {

// FNV-1a, 64 bit, with its published starting value and prime.
inline uint64_t fnv(std::string_view bytes) {
    uint64_t hash = 0xcbf29ce484222325u;
    for (char byte : bytes) hash = (hash ^ static_cast<unsigned char>(byte)) * 0x100000001b3u;
    return hash;
}

inline std::string hex(uint64_t value) { return std::format("{:016x}", value); }

} // namespace orrery
