#pragma once

#include "core/error.h"
#include "core/random.h"

#include <compare>
#include <cstdint>
#include <string>
#include <string_view>

namespace orrery {

// The name an object, scene, prefab or asset keeps for good.
struct Id {
    enum class Kind : uint8_t { object, scene, prefab, asset };

    uint64_t bits = 0; // top 4 bits the kind, low 60 random

    static Id make(Kind kind, Random& random);
    static Result<Id> parse(std::string_view text);

    std::string text() const;
    Kind kind() const { return static_cast<Kind>(bits >> 60); }
    explicit operator bool() const { return bits != 0; }
    auto operator<=>(const Id&) const = default;
};

} // namespace orrery
