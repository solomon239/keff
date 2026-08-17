#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace keff::transport {

struct TempSelect {
    double kT = -1.0;
    bool interpolate = false;
    std::uint64_t* seed = nullptr;
};

std::vector<int> temperaturesToRead(const std::vector<int>& available, const std::vector<double>& requestedK, bool interpolate, double tolerance,
                                    const std::string& name);

int nuclideTemperatureIndex(const std::vector<double>& kTs, double kT, bool interpolate, std::uint64_t* seed);

int thermalTemperatureIndex(const std::vector<double>& kTs, double kT, bool interpolate, std::uint64_t* seed);

}
