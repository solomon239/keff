#pragma once

#include <cstdint>

#include "core/Math.h"
#include "transport/NuclideData.h"

namespace keff::transport {

struct ResonanceSettings {
    bool enabled = false;
    double energyMin = 0.01;
    double energyMax = 1000.0;
};

Vec3 sampleCxsTarget(double awr, double energy, const Vec3& u, double kT, std::uint64_t* seed);

Vec3 sampleResonantTarget(const Nuclide& nuc, double energy, const Vec3& u, double kT, const ResonanceSettings& settings, std::uint64_t* seed);

}
