#pragma once

#include <bit>
#include <cstdint>
#include <random>

namespace orrery {

// The multiplier from PCG's reference code.
inline constexpr uint64_t pcgMultiplier = 6364136223846793005u;
// Stream 54, made odd the way the reference code does it. PCG's published demo uses this stream, so a test can hold our numbers
// against theirs. Changing either value changes every number, and saved replays stop matching.
inline constexpr uint64_t pcgIncrement = 54 * 2 + 1;

// PCG-XSH-RR 64/32. The same seed gives the same numbers with any compiler.
class Random {
public:
    // The two steps around the addition are how the reference code seeds, and the published numbers depend on them.
    explicit Random(uint64_t seed) {
        next();
        current += seed;
        next();
    }

    static Random fresh() {
        std::random_device device;
        uint64_t high = device();
        uint64_t low = device();
        return Random(high << 32 | low);
    }

    uint32_t next() {
        uint64_t old = current;
        current = old * pcgMultiplier + pcgIncrement;
        auto shifted = static_cast<uint32_t>((old >> 18 ^ old) >> 27);
        return std::rotr(shifted, static_cast<int>(old >> 59));
    }

    // Divided by 2 to the 32, one more than the largest draw, so 1 is never reached.
    double unit() { return next() / 4294967296.0; }

    uint64_t state() const { return current; }

private:
    uint64_t current = 0;
};

} // namespace orrery
