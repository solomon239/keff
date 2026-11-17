#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <QCoreApplication>

#include "transport/PhotonData.h"
#include "transport/Rng.h"
#include "transport/charged/IonPhysics.h"

using namespace keff;
using namespace keff::transport;
using namespace keff::transport::charged;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("%-110s %s\n", what.c_str(), ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

constexpr double kElectronRadiusCm = 2.8179403262e-13;
constexpr double kBarn = 1.0e-24;

double rutherfordCm(double z1, double z2, double tCmEv, double theta1, double theta2) {
    const double e2 = kElectronRadiusCm * kMassElectronEv;
    const double k = z1 * z2 * e2 / (4.0 * tCmEv);
    const double s1 = std::sin(0.5 * theta1);
    const double s2 = std::sin(0.5 * theta2);
    return 4.0 * kPi * k * k * (1.0 / (s1 * s1) - 1.0 / (s2 * s2));
}

double labToCm(double thetaLab, double ratio) {
    double lo = thetaLab;
    double hi = kPi;
    for (int i = 0; i < 80; ++i) {
        const double mid = 0.5 * (lo + hi);
        const double tl = std::atan2(std::sin(mid), std::cos(mid) + ratio);
        const double angle = tl < 0.0 ? tl + kPi : tl;
        if (angle < thetaLab) lo = mid;
        else hi = mid;
    }
    return 0.5 * (lo + hi);
}

double twoBodyEnergyRatio(double thetaLab, double m, double bigM) {
    const double s = std::sin(thetaLab);
    const double root = std::sqrt(std::max(bigM * bigM - m * m * s * s, 0.0));
    const double r = (m * std::cos(thetaLab) + root) / (m + bigM);
    return r * r;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(charged);
    const char* env = std::getenv("KEFF_TEST_PHOTON");
    if (!env) return 1;
    const std::string dir = env;
    const long n = argc > 1 ? std::atol(argv[1]) : 20000000;

    BremsstrahlungGrid grid;
    auto au = PhotonInteraction::load(dir + "/Au.h5", "Au", &grid, 1000.0);
    const double rho = 19.32;
    const double molar = 196.96657;
    const double atomDensity = rho * 6.02214076e23 / molar;
    std::vector<BremsstrahlungComponent> comps{{au.get(), rho * 0.602214076 / molar}};
    auto tables = buildIonTables(comps, {molar}, rho);
    tables->singleScattering = true;

    const double energy = 5.486e6;
    const double thickness = 1.0e-5;
    const double targetMass = tables->targets[0].massEv;
    const double massRatio = kAlphaMassEv / targetMass;
    const double eMid = energy - 0.5 * ionStoppingPower(*tables, 2, kAlphaMassEv, energy) * thickness;
    const double tCm = eMid * targetMass / (targetMass + kAlphaMassEv);

    const std::vector<double> edges = {8, 12, 18, 27, 40, 60, 90, 130, 180};
    std::vector<long> counts(edges.size() - 1, 0);
    std::vector<double> ratioSum(edges.size() - 1, 0.0);
    std::uint64_t seed = 11;
    long backward = 0;
    for (long i = 0; i < n; ++i) {
        double e = energy;
        Vec3 r{0, 0, 0};
        Vec3 u{0, 0, 1};
        bool done = false;
        while (!done) {
            double d = u.z > 1.0e-12 ? (thickness - r.z) / u.z : (u.z < -1.0e-12 ? -r.z / u.z : 1.0e9);
            d = std::max(d, 1.0e-12);
            const ChargedStep st = ionStep(*tables, 2, kAlphaMassEv, e, r, u, d, &seed);
            if (st.stopped) break;
            if ((r.z >= thickness - 1.0e-11 && u.z > 0.0) || (r.z <= 1.0e-11 && u.z < 0.0)) done = true;
        }
        if (!done) continue;
        const double th = std::acos(std::clamp(u.z, -1.0, 1.0)) * 180.0 / kPi;
        if (th > 90.0) ++backward;
        for (std::size_t b = 0; b + 1 < edges.size(); ++b)
            if (th >= edges[b] && th < edges[b + 1]) {
                ++counts[b];
                ratioSum[b] += e / energy / twoBodyEnergyRatio(th * kPi / 180.0, kAlphaMassEv, targetMass);
            }
    }

    std::printf("   5.486 MeV alpha, gold foil %.3f um, %ld alpha particles, atom density %.4e per cm3, mid-foil energy %.4f MeV\n", thickness * 1e4, n, atomDensity, eMid * 1e-6);
    std::printf("   %-14s %10s %12s %8s %12s\n", "lab angle", "counted", "analytic", "sigma", "E'/E ratio");
    double chi2 = 0.0;
    int bins = 0;
    bool allWithin = true;
    for (std::size_t b = 0; b + 1 < edges.size(); ++b) {
        const double t1 = labToCm(edges[b] * kPi / 180.0, massRatio);
        const double t2 = labToCm(edges[b + 1] * kPi / 180.0, massRatio);
        const double sigma = rutherfordCm(2.0, 79.0, tCm, t1, t2);
        const double expected = static_cast<double>(n) * atomDensity * thickness * sigma;
        const double dev = (counts[b] - expected) / std::sqrt(std::max(expected, 1.0));
        chi2 += dev * dev;
        ++bins;
        if (std::abs(dev) > 4.0) allWithin = false;
        std::printf("   %5.0f-%-5.0f deg %10ld %12.1f %8.2f %12.4f\n", edges[b], edges[b + 1], counts[b], expected, dev, counts[b] ? ratioSum[b] / counts[b] : 0.0);
    }
    check(allWithin, "counts in every lab-angle bin from 8 to 180 degrees within 4 sigma of the analytic Rutherford cross section (absolute)");
    check(chi2 / bins < 3.0, "chi-square per bin of the eight bins below 3 (value " + std::to_string(chi2 / bins) + ")");
    check(backward > 0, "alpha particles scattered beyond 90 degrees are produced (counted " + std::to_string(backward) + ")");

    bool energyOk = true;
    for (std::size_t b = 0; b + 1 < edges.size(); ++b)
        if (counts[b] > 30 && (edges[b + 1] <= 60.0 || edges[b] >= 130.0) && std::abs(ratioSum[b] / counts[b] - 1.0) > 0.03) energyOk = false;
    check(energyOk, "energy of the scattered alpha particle follows two-body kinematics for the gold nucleus within 3 percent (bins below 60 and above 130 degrees; near 90 degrees the path inside the slab is long)");

    {
        const double eTot = energy + kAlphaMassEv;
        const double pLab = std::sqrt(energy * (energy + 2.0 * kAlphaMassEv));
        const double eCm = std::sqrt(kAlphaMassEv * kAlphaMassEv + targetMass * targetMass + 2.0 * eTot * targetMass);
        const double mu = kAlphaMassEv * targetMass / eCm;
        const double pCm = pLab * targetMass / eCm;
        const double mom2 = pCm * pCm;
        const double invBeta2 = 1.0 + mu * mu / mom2;
        const double screening = ionScreening(2, 79, mom2, invBeta2);
        const double factor = ionCoulombFactor(2, 79, mom2, invBeta2);
        const double theta0 = 8.0 * kPi / 180.0;
        const double xCut = 1.0 - std::cos(theta0);
        std::uint64_t s2 = 5;
        const long m = 4000000;
        long above = 0;
        for (long i = 0; i < m; ++i)
            if (ionSampleOneMinusCos(screening, xCut, prn(&s2)) > 1.0) ++above;
        const double model = ionHardCrossSection(factor, screening, 1.0) / ionHardCrossSection(factor, screening, xCut);
        const double sampled = static_cast<double>(above) / m;
        const double analytic = rutherfordCm(1.0, 1.0, 1.0, 0.5 * kPi, kPi) / rutherfordCm(1.0, 1.0, 1.0, theta0, kPi);
        std::printf("   fraction of single scatters beyond 90 degrees (centre of mass) among those above 8 degrees: sampled %.5f, cross-section ratio %.5f, analytic %.5f; screening parameter %.3e\n", sampled, model, analytic, screening);
        check(std::abs(sampled - model) < 5.0 * std::sqrt(model * (1.0 - model) / m), "sampler agrees with the integrated cross section it was built from");
        check(std::abs(model / analytic - 1.0) < 1.0e-3, "screened cross section equals the unscreened Rutherford ratio to 0.1 percent above 8 degrees");
    }

    {
        double sumW = 0.0;
        double sumV = 0.0;
        std::vector<double> value;
        std::vector<double> sigma;
        for (std::size_t b = 0; b + 1 < edges.size(); ++b) {
            const double s1 = std::sin(0.5 * edges[b] * kPi / 180.0);
            const double s2 = std::sin(0.5 * edges[b + 1] * kPi / 180.0);
            const double weight = 1.0 / (s1 * s1) - 1.0 / (s2 * s2);
            value.push_back(counts[b] / weight);
            sigma.push_back(std::sqrt(static_cast<double>(std::max(counts[b], 1L))) / weight);
            sumW += 1.0 / (sigma.back() * sigma.back());
            sumV += value.back() / (sigma.back() * sigma.back());
        }
        const double mean = sumV / sumW;
        bool scaling = true;
        for (std::size_t b = 0; b < value.size(); ++b)
            if (std::abs(value[b] - mean) > 4.0 * sigma[b]) scaling = false;
        check(scaling, "counts divided by (1/sin^2(theta1/2) - 1/sin^2(theta2/2)) are constant across bins within 4 sigma: 1/sin^4(theta/2) scaling");
    }

    std::printf("TUTORIAL RUTHERFORD %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
