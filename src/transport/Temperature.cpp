#include "transport/Temperature.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "transport/Rng.h"

namespace keff::transport {

namespace {

bool contains(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

std::string listOf(const std::vector<int>& v) {
    std::string s;
    for (std::size_t i = 0; i < v.size(); ++i) s += (i ? ", " : "") + std::to_string(v[i]);
    return s;
}

}

std::vector<int> temperaturesToRead(const std::vector<int>& available, const std::vector<double>& requestedK, bool interpolate, double tolerance,
                                    const std::string& name) {
    std::vector<int> read;
    if (available.empty()) throw std::runtime_error(name + " has no temperatures");
    if (!interpolate) {
        for (double desired : requestedK) {
            double minDelta = std::numeric_limits<double>::infinity();
            int actual = 0;
            for (int t : available) {
                const double delta = std::abs(t - desired);
                if (delta < minDelta) {
                    actual = t;
                    minDelta = delta;
                }
            }
            if (std::abs(actual - desired) < tolerance) {
                if (!contains(read, actual)) read.push_back(actual);
            } else {
                throw std::runtime_error("The nuclear data library has no data for " + name + " at or near " + std::to_string(static_cast<int>(std::lround(desired))) +
                                         " K (available: " + listOf(available) + " K). Raise the temperature tolerance or use interpolation between library temperatures.");
            }
        }
    } else {
        for (double desired : requestedK) {
            bool found = false;
            for (std::size_t j = 0; j + 1 < available.size(); ++j) {
                if (available[j] <= desired && desired < available[j + 1]) {
                    if (!contains(read, available[j])) read.push_back(available[j]);
                    if (!contains(read, available[j + 1])) read.push_back(available[j + 1]);
                    found = true;
                }
            }
            if (found) continue;
            if (std::abs(desired - available.front()) <= tolerance) {
                if (!contains(read, available.front())) read.push_back(available.front());
                continue;
            }
            if (std::abs(desired - available.back()) <= tolerance) {
                if (!contains(read, available.back())) read.push_back(available.back());
                continue;
            }
            throw std::runtime_error("The nuclear data library has no data for " + name + " at temperatures that bound " + std::to_string(static_cast<int>(std::lround(desired))) +
                                     " K (available: " + listOf(available) + " K).");
        }
    }
    std::sort(read.begin(), read.end());
    return read;
}

int nuclideTemperatureIndex(const std::vector<double>& kTs, double kT, bool interpolate, std::uint64_t* seed) {
    if (kTs.size() <= 1) return 0;
    if (!interpolate) {
        int best = 0;
        double maxDiff = std::numeric_limits<double>::infinity();
        for (std::size_t t = 0; t < kTs.size(); ++t) {
            const double diff = std::abs(kTs[t] - kT);
            if (diff < maxDiff) {
                best = static_cast<int>(t);
                maxDiff = diff;
            }
        }
        return best;
    }
    if (kT < kTs.front()) return 0;
    if (kT >= kTs.back()) return static_cast<int>(kTs.size()) - 1;
    std::size_t i = 0;
    for (; i + 1 < kTs.size(); ++i)
        if (kTs[i] <= kT && kT < kTs[i + 1]) break;
    const double f = (kT - kTs[i]) / (kTs[i + 1] - kTs[i]);
    if (f > prn(seed)) ++i;
    return static_cast<int>(i);
}

int thermalTemperatureIndex(const std::vector<double>& kTs, double kT, bool interpolate, std::uint64_t* seed) {
    const std::size_t n = kTs.size();
    if (n <= 1) return 0;
    std::size_t i = 0;
    if (!interpolate) {
        while (kTs[i + 1] < kT && i + 1 < n - 1) ++i;
        if (kT - kTs[i] > kTs[i + 1] - kT) ++i;
        return static_cast<int>(i);
    }
    if (kT < kTs.front()) return 0;
    if (kT > kTs.back()) return static_cast<int>(n) - 1;
    while (kTs[i + 1] < kT && i + 1 < n - 1) ++i;
    const double f = (kT - kTs[i]) / (kTs[i + 1] - kTs[i]);
    if (f > prn(seed)) ++i;
    return static_cast<int>(i);
}

}
