#include "transport/ResonanceScattering.h"

#include <algorithm>
#include <cmath>

#include "transport/Rng.h"

namespace keff::transport {

namespace {

constexpr double kPi = 3.14159265358979323846;

Vec3 rotate(const Vec3& u, double mu, std::uint64_t* seed) {
    const double phi = 2.0 * kPi * prn(seed);
    const double sinphi = std::sin(phi), cosphi = std::cos(phi);
    const double a = std::sqrt(std::fmax(0.0, 1.0 - mu * mu));
    double b = std::sqrt(std::fmax(0.0, 1.0 - u.z * u.z));
    if (b > 1e-10) {
        return {mu * u.x + a * (u.x * u.z * cosphi - u.y * sinphi) / b, mu * u.y + a * (u.y * u.z * cosphi + u.x * sinphi) / b,
                mu * u.z - a * b * cosphi};
    }
    b = std::sqrt(1.0 - u.y * u.y);
    return {mu * u.x + a * (-u.x * u.y * sinphi + u.z * cosphi) / b, mu * u.y + a * b * sinphi,
            mu * u.z - a * (u.y * u.z * sinphi + u.x * cosphi) / b};
}

int lowerBoundIndex(const std::vector<double>& v, double x) {
    if (v.front() == x) return 0;
    const int i = static_cast<int>(std::lower_bound(v.begin(), v.end(), x) - v.begin()) - 1;
    return i < 0 ? 0 : i;
}

int boundIndex(const std::vector<double>& v, double x) {
    if (x < v.front()) return 0;
    if (x > v.back()) return static_cast<int>(v.size()) - 2;
    return lowerBoundIndex(v, x);
}

}

Vec3 sampleCxsTarget(double awr, double e, const Vec3& u, double kT, std::uint64_t* seed) {
    const double betaVn = std::sqrt(awr * e / kT);
    const double alpha = 1.0 / (1.0 + std::sqrt(kPi) * betaVn / 2.0);
    double betaVtSq, mu;
    while (true) {
        const double r1 = prn(seed), r2 = prn(seed);
        if (prn(seed) < alpha) {
            betaVtSq = -std::log(r1 * r2);
        } else {
            const double c = std::cos(kPi / 2.0 * prn(seed));
            betaVtSq = -std::log(r1) - std::log(r2) * c * c;
        }
        const double betaVt = std::sqrt(betaVtSq);
        mu = uniform(-1.0, 1.0, seed);
        const double accept = std::sqrt(betaVn * betaVn + betaVtSq - 2.0 * betaVn * betaVt * mu) / (betaVn + betaVt);
        if (prn(seed) < accept) break;
    }
    const double vt = std::sqrt(betaVtSq * kT / awr);
    return rotate(u, mu, seed) * vt;
}

Vec3 sampleResonantTarget(const Nuclide& nuc, double e, const Vec3& u, double kT, const ResonanceSettings& rs, std::uint64_t* seed) {
    if (e > rs.energyMax) return {};
    if (e < rs.energyMin) return sampleCxsTarget(nuc.awr, e, u, kT, seed);
    const std::vector<double>& en = nuc.energy0K;
    const std::vector<double>& xs = nuc.elastic0K;
    const double eRed = std::sqrt(nuc.awr * e / kT);
    const double eLow = std::pow(std::max(0.0, eRed - 4.0), 2) * kT / nuc.awr;
    const double eUp = (eRed + 4.0) * (eRed + 4.0) * kT / nuc.awr;
    const int iLow = boundIndex(en, eLow);
    const int iUp = boundIndex(en, eUp);
    if (iUp == iLow) return sampleCxsTarget(nuc.awr, e, u, kT, seed);
    const std::size_t lo = static_cast<std::size_t>(iLow), up = static_cast<std::size_t>(iUp);
    double xsLow = xs[lo];
    double m = (xs[lo + 1] - xsLow) / (en[lo + 1] - en[lo]);
    xsLow += m * (eLow - en[lo]);
    double xsUp = xs[up];
    m = (xs[up + 1] - xsUp) / (en[up + 1] - en[up]);
    xsUp += m * (eUp - en[up]);
    double xsMax = *std::max_element(xs.begin() + static_cast<std::ptrdiff_t>(lo) + 1, xs.begin() + static_cast<std::ptrdiff_t>(up) + 1);
    xsMax = std::max({xsLow, xsMax, xsUp});
    const Vec3 vNeut = u * std::sqrt(e);
    while (true) {
        Vec3 vTarget;
        double eRel;
        while (true) {
            vTarget = sampleCxsTarget(nuc.awr, e, u, kT, seed);
            const Vec3 vRel = vNeut - vTarget;
            eRel = vRel.dot(vRel);
            if (eRel < eUp) break;
        }
        const double xs0 = nuc.elasticXs0K(eRel);
        if (prn(seed) < xs0 / xsMax) return vTarget;
    }
}

}
