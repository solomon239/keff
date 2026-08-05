#pragma once

#include <cstdint>

namespace keff::transport {

constexpr std::uint64_t kPrnMult = 6364136223846793005ULL;
constexpr std::uint64_t kPrnAdd = 1442695040888963407ULL;
constexpr std::uint64_t kPrnStride = 152917ULL;

struct SkipCoefficients {
    std::uint64_t multiplier;
    std::uint64_t increment;
};

inline SkipCoefficients skipCoefficients(std::uint64_t n) {
    std::uint64_t g = kPrnMult;
    std::uint64_t c = kPrnAdd;
    std::uint64_t gNew = 1;
    std::uint64_t cNew = 0;
    while (n > 0) {
        if (n & 1) {
            gNew *= g;
            cNew = cNew * g + c;
        }
        c *= (g + 1);
        g *= g;
        n >>= 1;
    }
    return {gNew, cNew};
}

inline std::uint64_t futureSeed(std::uint64_t n, std::uint64_t seed) {
    const SkipCoefficients k = skipCoefficients(n);
    return k.multiplier * seed + k.increment;
}

inline double prn(std::uint64_t* seed) {
    *seed = kPrnMult * (*seed) + kPrnAdd;
    const std::uint64_t word = ((*seed >> ((*seed >> 59u) + 5u)) ^ *seed) * 12605985483714917081ULL;
    const std::uint64_t result = (word >> 43u) ^ word;
    return static_cast<double>(result) * 5.421010862427522e-20;
}

inline std::uint64_t initSeed(std::uint64_t id, std::uint64_t master) { return futureSeed(id * kPrnStride, master); }

inline double uniform(double a, double b, std::uint64_t* seed) { return a + (b - a) * prn(seed); }

}
