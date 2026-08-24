#include "transport/charged/ElectronPhysics.h"

#include <algorithm>
#include <cmath>

#include "transport/PhotonData.h"
#include "transport/Rng.h"

namespace keff::transport::charged {

namespace {

constexpr double kElectronRadiusCm = 2.8179403262e-13;
constexpr double kTwoPiMc2Re2 = 2.0 * kPi * kElectronRadiusCm * kElectronRadiusCm * kMassElectronEv;
constexpr double kPiRe2 = kPi * kElectronRadiusCm * kElectronRadiusCm;
constexpr double kBarnPerCm2 = 1.0e24;

double tmaxOf(bool positron, double e) { return positron ? e : 0.5 * e; }

double colBracket(bool positron, double tau, double d, double eexc2) {
    const double gam = tau + 1.0;
    const double gamma2 = gam * gam;
    const double bg2 = tau * (tau + 2.0);
    const double beta2 = bg2 / gamma2;
    if (!positron) {
        return std::log(2.0 * (tau + 2.0) / eexc2) - 1.0 - beta2 + std::log((tau - d) * d) + tau / (tau - d) + (0.5 * d * d + (2.0 * tau + 1.0) * std::log(1.0 - d / tau)) / gamma2;
    }
    const double d2 = d * d * 0.5;
    const double d3 = d2 * d / 1.5;
    const double d4 = d3 * d * 0.75;
    const double y = 1.0 / (1.0 + gam);
    return std::log(2.0 * (tau + 2.0) / eexc2) + std::log(tau * d) - beta2 * (tau + 2.0 * d - y * (3.0 * d2 + y * (d - d3 + y * (d2 - tau * d3 + d4)))) / tau;
}

double crossPerElectron(bool positron, double kinetic, double cut) {
    const double tmax = tmaxOf(positron, kinetic);
    if (cut >= tmax) return 0.0;
    const double xmin = cut / kinetic;
    const double xmax = tmax / kinetic;
    const double tau = kinetic / kMassElectronEv;
    const double gam = tau + 1.0;
    const double gamma2 = gam * gam;
    const double beta2 = tau * (tau + 2.0) / gamma2;
    double cross;
    if (!positron) {
        const double gg = (2.0 * gam - 1.0) / gamma2;
        cross = ((xmax - xmin) * (1.0 - gg + 1.0 / (xmin * xmax) + 1.0 / ((1.0 - xmin) * (1.0 - xmax))) - gg * std::log(xmax * (1.0 - xmin) / (xmin * (1.0 - xmax)))) / beta2;
    } else {
        const double y = 1.0 / (1.0 + gam);
        const double y2 = y * y;
        const double y12 = 1.0 - 2.0 * y;
        const double b1 = 2.0 - y2;
        const double b2 = y12 * (3.0 + y2);
        const double y122 = y12 * y12;
        const double b4 = y122 * y12;
        const double b3 = b4 + y122;
        cross = (xmax - xmin) * (1.0 / (beta2 * xmin * xmax) + b2 - 0.5 * b3 * (xmin + xmax) + b4 * (xmin * xmin + xmin * xmax + xmax * xmax) / 3.0) - b1 * std::log(xmax / xmin);
    }
    return cross * kTwoPiMc2Re2 / kinetic;
}

double annihilationPerElectron(double kinetic) {
    const double ekin = std::max(1.0, kinetic);
    const double tau = ekin / kMassElectronEv;
    const double gam = tau + 1.0;
    const double gamma2 = gam * gam;
    const double bg2 = tau * (tau + 2.0);
    const double bg = std::sqrt(bg2);
    return kPiRe2 * ((gamma2 + 4.0 * gam + 1.0) * std::log(gam + bg) - (gam + 3.0) * bg) / (bg2 * (gam + 1.0));
}

double interpolateRow(const std::vector<double>& w, std::size_t nK, const std::vector<double>& energy, double e, std::size_t k) {
    const std::size_t n = energy.size();
    if (e <= energy.front()) return w[k];
    if (e >= energy.back()) return w[(n - 1) * nK + k];
    const std::size_t j = static_cast<std::size_t>(std::upper_bound(energy.begin(), energy.end(), e) - energy.begin()) - 1;
    const double f = std::log(e / energy[j]) / std::log(energy[j + 1] / energy[j]);
    return w[j * nK + k] * (1.0 - f) + w[(j + 1) * nK + k] * f;
}

void rowIntegrals(const std::vector<double>& kappa, const std::vector<double>& row, double kc, double& above, double& below, double& total) {
    const std::size_t nK = kappa.size();
    above = 0.0;
    below = 0.0;
    total = 0.0;
    for (std::size_t i = 0; i + 1 < nK; ++i) {
        const double k0 = kappa[i];
        const double k1 = kappa[i + 1];
        const double w0 = row[i];
        const double w1 = row[i + 1];
        total += 0.5 * (w0 + w1) * (k1 - k0);
        const double slope = (w1 - w0) / (k1 - k0);
        const double lo = std::max(k0, kc);
        if (lo >= k1) {
            below += 0.5 * (w0 + w1) * (k1 - k0);
            continue;
        }
        if (kc > k0) {
            const double wc = w0 + slope * (kc - k0);
            below += 0.5 * (w0 + wc) * (kc - k0);
        }
        const double a = w0 + slope * (lo - k0) - slope * lo;
        above += a * std::log(k1 / lo) + slope * (k1 - lo);
    }
}

double radiationLengthOf(const std::vector<BremsstrahlungComponent>& components) {
    constexpr double alpha = 1.0 / kInverseFineStructure;
    double sum = 0.0;
    for (const BremsstrahlungComponent& c : components) {
        const double z = c.element->Z;
        double lrad;
        double lprad;
        if (c.element->Z == 1) {
            lrad = 5.31;
            lprad = 6.144;
        } else if (c.element->Z == 2) {
            lrad = 4.79;
            lprad = 5.621;
        } else if (c.element->Z == 3) {
            lrad = 4.74;
            lprad = 5.805;
        } else if (c.element->Z == 4) {
            lrad = 4.71;
            lprad = 5.924;
        } else {
            lrad = std::log(184.15 * std::pow(z, -1.0 / 3.0));
            lprad = std::log(1194.0 * std::pow(z, -2.0 / 3.0));
        }
        const double a2 = alpha * z * alpha * z;
        const double f = a2 * (1.0 / (1.0 + a2) + 0.20206 - 0.0369 * a2 + 0.0083 * a2 * a2 - 0.002 * a2 * a2 * a2);
        sum += c.atomDensity * kBarnPerCm2 * (z * z * (lrad - f) + z * lprad);
    }
    return 1.0 / (4.0 * alpha * kElectronRadiusCm * kElectronRadiusCm * sum);
}

}

double radiationLength(const std::vector<BremsstrahlungComponent>& components) { return radiationLengthOf(components); }

double interpolateLogLog(const std::vector<double>& x, const std::vector<double>& y, double xv) {
    if (xv <= x.front()) return y.front();
    if (xv >= x.back()) return y.back();
    const std::size_t j = static_cast<std::size_t>(std::upper_bound(x.begin(), x.end(), xv) - x.begin()) - 1;
    const double f = std::log(xv / x[j]) / std::log(x[j + 1] / x[j]);
    if (y[j] <= 0.0 || y[j + 1] <= 0.0) return y[j] * (1.0 - f) + y[j + 1] * f;
    return std::exp(std::log(y[j]) * (1.0 - f) + std::log(y[j + 1]) * f);
}

Vec3 rotateDirection(const Vec3& axis, double cosTheta, double phi) {
    const double sinTheta = std::sqrt(std::max(0.0, 1.0 - cosTheta * cosTheta));
    const double cp = std::cos(phi) * sinTheta;
    const double sp = std::sin(phi) * sinTheta;
    const double b = 1.0 - axis.z * axis.z;
    if (b > 1.0e-12) {
        const double s = std::sqrt(b);
        return {axis.x * cosTheta + (axis.x * axis.z * cp - axis.y * sp) / s, axis.y * cosTheta + (axis.y * axis.z * cp + axis.x * sp) / s, axis.z * cosTheta - s * cp};
    }
    const double sign = axis.z >= 0.0 ? 1.0 : -1.0;
    return {cp, sp * sign, cosTheta * sign};
}

std::unique_ptr<ElectronTables> buildElectronTables(const std::vector<BremsstrahlungComponent>& components, double massDensity, const BremsstrahlungGrid& grid, double deltaCutEv,
                                                    double bremCutEv, double lowEnergyEv) {
    auto t = std::make_unique<ElectronTables>();
    const std::size_t nE = grid.energy.size();
    const std::size_t nK = grid.photonEnergy.size();
    t->energy = grid.energy;
    t->kappa = grid.photonEnergy;
    t->deltaCut = deltaCutEv;
    t->bremCut = bremCutEv;
    t->massDensity = massDensity;
    t->lowEnergy = lowEnergyEv;
    double nel = 0.0;
    double logI = 0.0;
    for (const BremsstrahlungComponent& c : components) {
        nel += c.atomDensity * c.element->Z;
        logI += c.atomDensity * c.element->Z * std::log(c.element->meanExcitationEnergy());
    }
    logI /= nel;
    t->electronDensity = nel * kBarnPerCm2;
    for (const BremsstrahlungComponent& c : components) t->zzDensity += c.atomDensity * kBarnPerCm2 * c.element->Z * (c.element->Z + 1.0);
    t->radiationLength = radiationLengthOf(components);
    const double eexc = std::exp(logI) / kMassElectronEv;
    const double eexc2 = eexc * eexc;
    for (int sp = 0; sp < 2; ++sp) {
        const bool positron = sp == 1;
        ElectronSpecies& s = t->species[sp];
        std::vector<double> col;
        std::vector<double> rad;
        std::vector<double> dcs;
        materialStoppingPowers(components, massDensity, grid, positron, col, rad, dcs);
        if (sp == 0) t->dcsWeighted = dcs;
        s.sColRestricted.assign(nE, 0.0);
        s.sRadRestricted.assign(nE, 0.0);
        s.sigmaDelta.assign(nE, 0.0);
        s.sigmaBrem.assign(nE, 0.0);
        s.sTotal.assign(nE, 0.0);
        s.sCollisionFull = col;
        s.sRadiativeFull = rad;
        for (std::size_t i = 0; i < nE; ++i) {
            const double e = grid.energy[i];
            const double tau = e / kMassElectronEv;
            const double beta2 = tau * (tau + 2.0) / ((tau + 1.0) * (tau + 1.0));
            const double prefactor = kTwoPiMc2Re2 * t->electronDensity / beta2;
            const double tmax = tmaxOf(positron, e);
            const double dFull = tmax / kMassElectronEv;
            const double bracketFull = colBracket(positron, tau, dFull * (1.0 - 1.0e-9), eexc2);
            const double delta = bracketFull - col[i] / prefactor;
            const double d = std::min(deltaCutEv, tmax * (1.0 - 1.0e-9)) / kMassElectronEv;
            const double bracket = colBracket(positron, tau, d, eexc2) - delta;
            s.sColRestricted[i] = std::max(0.0, prefactor * bracket);
            s.sigmaDelta[i] = t->electronDensity * crossPerElectron(positron, e, deltaCutEv);
            const double kc = std::min(bremCutEv / e, 1.0);
            std::vector<double> row(nK);
            for (std::size_t k = 0; k < nK; ++k) row[k] = dcs[i * nK + k];
            double above;
            double below;
            double total;
            rowIntegrals(grid.photonEnergy, row, kc, above, below, total);
            s.sigmaBrem[i] = above / beta2;
            s.sRadRestricted[i] = e * below / beta2;
            s.sTotal[i] = col[i] + rad[i];
        }
        s.rangeRestricted.assign(nE, 0.0);
        s.csdaRange.assign(nE, 0.0);
        double r0 = 0.0;
        double c0 = 0.0;
        {
            const double e0 = grid.energy[0];
            const double sr = s.sColRestricted[0] + s.sRadRestricted[0];
            r0 = 2.0 * e0 / std::max(sr, 1.0e-30);
            c0 = 2.0 * e0 / std::max(s.sTotal[0], 1.0e-30);
        }
        s.rangeRestricted[0] = r0;
        s.csdaRange[0] = c0;
        for (std::size_t i = 1; i < nE; ++i) {
            const double a = grid.energy[i - 1];
            const double b = grid.energy[i];
            const int n = 16;
            double ir = 0.0;
            double ic = 0.0;
            for (int m = 0; m < n; ++m) {
                const double e1 = a * std::pow(b / a, static_cast<double>(m) / n);
                const double e2 = a * std::pow(b / a, static_cast<double>(m + 1) / n);
                const double sr1 = interpolateLogLog(grid.energy, s.sColRestricted, e1) + interpolateLogLog(grid.energy, s.sRadRestricted, e1);
                const double sr2 = interpolateLogLog(grid.energy, s.sColRestricted, e2) + interpolateLogLog(grid.energy, s.sRadRestricted, e2);
                const double st1 = interpolateLogLog(grid.energy, s.sTotal, e1);
                const double st2 = interpolateLogLog(grid.energy, s.sTotal, e2);
                ir += 0.5 * (e1 / sr1 + e2 / sr2) * std::log(e2 / e1);
                ic += 0.5 * (e1 / st1 + e2 / st2) * std::log(e2 / e1);
            }
            s.rangeRestricted[i] = s.rangeRestricted[i - 1] + ir;
            s.csdaRange[i] = s.csdaRange[i - 1] + ic;
        }
    }
    return t;
}

double rangeAt(const ElectronTables& t, bool positron, double energy) {
    const ElectronSpecies& s = t.species[positron ? 1 : 0];
    if (energy <= t.energy.front()) {
        const double r0 = s.rangeRestricted.front();
        return r0 * std::sqrt(energy / t.energy.front());
    }
    return interpolateLogLog(t.energy, s.rangeRestricted, energy);
}

double energyAtRange(const ElectronTables& t, bool positron, double range) {
    const ElectronSpecies& s = t.species[positron ? 1 : 0];
    if (range <= s.rangeRestricted.front()) {
        const double f = range / s.rangeRestricted.front();
        return t.energy.front() * f * f;
    }
    if (range >= s.rangeRestricted.back()) return t.energy.back();
    const std::size_t j = static_cast<std::size_t>(std::upper_bound(s.rangeRestricted.begin(), s.rangeRestricted.end(), range) - s.rangeRestricted.begin()) - 1;
    const double f = std::log(range / s.rangeRestricted[j]) / std::log(s.rangeRestricted[j + 1] / s.rangeRestricted[j]);
    return t.energy[j] * std::pow(t.energy[j + 1] / t.energy[j], f);
}

namespace {

double sampleBremKappa(const ElectronTables& t, double energy, double kc, std::uint64_t* seed) {
    const std::size_t nK = t.kappa.size();
    std::vector<double> row(nK);
    for (std::size_t k = 0; k < nK; ++k) row[k] = interpolateRow(t.dcsWeighted, nK, t.energy, energy, k);
    std::vector<double> mass(nK - 1, 0.0);
    double total = 0.0;
    for (std::size_t i = 0; i + 1 < nK; ++i) {
        const double k0 = t.kappa[i];
        const double k1 = t.kappa[i + 1];
        const double lo = std::max(k0, kc);
        if (lo >= k1) continue;
        const double w0 = row[i];
        const double w1 = row[i + 1];
        const double slope = (w1 - w0) / (k1 - k0);
        const double a = w0 + slope * (lo - k0) - slope * lo;
        mass[i] = a * std::log(k1 / lo) + slope * (k1 - lo);
        total += mass[i];
    }
    if (total <= 0.0) return 1.0;
    double pick = prn(seed) * total;
    std::size_t seg = nK - 2;
    for (std::size_t i = 0; i + 1 < nK; ++i) {
        if (pick <= mass[i]) {
            seg = i;
            break;
        }
        pick -= mass[i];
    }
    const double k0 = t.kappa[seg];
    const double k1 = t.kappa[seg + 1];
    const double lo = std::max(k0, kc);
    const double w0 = row[seg];
    const double w1 = row[seg + 1];
    const double slope = (w1 - w0) / (k1 - k0);
    const double wlo = w0 + slope * (lo - k0);
    const double wmax = std::max(wlo, w1);
    for (int tries = 0; tries < 1000; ++tries) {
        const double k = lo * std::pow(k1 / lo, prn(seed));
        const double w = wlo + slope * (k - lo);
        if (prn(seed) * wmax <= w) return k;
    }
    return lo;
}

double highlandTheta0(double energy, double length, double x0) {
    const double tau = energy / kMassElectronEv;
    const double betaSq = tau * (tau + 2.0) / ((tau + 1.0) * (tau + 1.0));
    const double pbeta = std::sqrt(tau * (tau + 2.0)) * kMassElectronEv * std::sqrt(betaSq);
    const double x = length / x0;
    if (x <= 0.0) return 0.0;
    const double factor = 1.0 + 0.038 * std::log(x / betaSq);
    return 13.6e6 / pbeta * std::sqrt(x) * std::max(0.25, factor);
}

}

ChargedStep electronStep(const ElectronTables& t, bool positron, double& energy, Vec3& r, Vec3& u, double maxLength, std::uint64_t* seed, std::vector<ChargedSecondary>& out) {
    ChargedStep step;
    const ElectronSpecies& s = t.species[positron ? 1 : 0];
    if (energy <= t.lowEnergy) {
        step.deposit = energy;
        step.stopped = true;
        step.annihilatedAtRest = positron;
        energy = 0.0;
        return step;
    }
    const double range = rangeAt(t, positron, energy);
    const double sigmaD = interpolateLogLog(t.energy, s.sigmaDelta, energy);
    const double sigmaB = interpolateLogLog(t.energy, s.sigmaBrem, energy);
    const double sigmaA = positron ? t.electronDensity * annihilationPerElectron(energy) : 0.0;
    const double sigma = sigmaD + sigmaB + sigmaA;
    const double dDiscrete = sigma > 0.0 ? -std::log(prn(seed)) / sigma : kInf;
    const double lossLimit = std::max(0.2 * range, std::min(range, 1.0e-4));
    const double mscLimit = std::max(0.04 * range, std::min(range, 1.0e-4));
    const bool isDiscrete = dDiscrete <= std::min({maxLength, lossLimit, mscLimit});
    double length = std::min({maxLength, dDiscrete, lossLimit, mscLimit});
    bool reachedEnd = false;
    if (length >= range) {
        length = range;
        reachedEnd = true;
    }
    const double mean = reachedEnd ? energy : energy - energyAtRange(t, positron, range - length);
    double loss = mean;
    if (!reachedEnd && mean > 0.0) {
        const double tau = energy / kMassElectronEv;
        const double beta2 = tau * (tau + 2.0) / ((tau + 1.0) * (tau + 1.0));
        const double tcut = std::min(t.deltaCut, tmaxOf(positron, energy));
        const double variance = kTwoPiMc2Re2 * t.electronDensity * length * tcut * (1.0 - 0.5 * beta2) / beta2;
        const double sd = std::sqrt(std::max(0.0, variance));
        if (sd > 0.0) {
            const double u1 = std::max(prn(seed), 1.0e-300);
            const double u2 = prn(seed);
            const double g = std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * kPi * u2);
            loss = std::clamp(mean + sd * g, 0.0, std::min(energy, 3.0 * mean + 3.0 * sd));
        }
    }
    const double energyStart = energy;
    r += u * length;
    step.length = length;
    if (reachedEnd) {
        step.deposit = energy;
        step.stopped = true;
        step.annihilatedAtRest = positron;
        energy = 0.0;
        return step;
    }
    energy -= loss;
    step.deposit = loss;
    if (!(energy > t.lowEnergy)) {
        step.deposit += energy;
        step.stopped = true;
        step.annihilatedAtRest = positron;
        energy = 0.0;
        return step;
    }
    const double th0 = highlandTheta0(0.5 * (energy + energyStart), length, t.radiationLength);
    if (th0 > 0.0) {
        const double a = std::sqrt(-2.0 * std::log(std::max(prn(seed), 1.0e-300))) * th0;
        const double theta = std::min(a, kPi);
        u = rotateDirection(u, std::cos(theta), 2.0 * kPi * prn(seed));
        const double thetaCut = 3.5 * th0;
        if (thetaCut < kPi) {
            const double em = 0.5 * (energy + energyStart);
            const double tau = em / kMassElectronEv;
            const double betaSq = tau * (tau + 2.0) / ((tau + 1.0) * (tau + 1.0));
            const double pbeta = std::sqrt(tau * (tau + 2.0)) * kMassElectronEv * std::sqrt(betaSq);
            const double k = 4.0 * kElectronRadiusCm * kElectronRadiusCm * kMassElectronEv * kMassElectronEv / (pbeta * pbeta);
            const double expected = t.zzDensity * length * kPi * k / (thetaCut * thetaCut);
            if (prn(seed) < 1.0 - std::exp(-expected)) {
                const double ratio = thetaCut * thetaCut / (kPi * kPi);
                const double big = thetaCut / std::sqrt(1.0 - prn(seed) * (1.0 - ratio));
                u = rotateDirection(u, std::cos(std::min(big, kPi)), 2.0 * kPi * prn(seed));
            }
        }
    }
    if (!isDiscrete) return step;
    step.discrete = true;
    const double pick = prn(seed) * sigma;
    if (pick < sigmaD) {
        const double tmax = tmaxOf(positron, energy);
        const double tmin = t.deltaCut;
        if (tmin >= tmax) return step;
        const double kin = energy;
        const double gam = kin / kMassElectronEv + 1.0;
        const double gamma2 = gam * gam;
        const double xmin = tmin / kin;
        const double xmax = tmax / kin;
        double x;
        if (!positron) {
            const double gg = (2.0 * gam - 1.0) / gamma2;
            double y = 1.0 - xmax;
            const double grej = 1.0 - gg * xmax + xmax * xmax * (1.0 - gg + (1.0 - gg * y) / (y * y));
            double z;
            do {
                const double r0 = prn(seed);
                x = xmin * xmax / (xmin * (1.0 - r0) + xmax * r0);
                y = 1.0 - x;
                z = 1.0 - gg * x + x * x * (1.0 - gg + (1.0 - gg * y) / (y * y));
            } while (grej * prn(seed) > z);
        } else {
            const double beta2 = 1.0 - 1.0 / gamma2;
            double y = 1.0 / (1.0 + gam);
            const double y2 = y * y;
            const double y12 = 1.0 - 2.0 * y;
            const double b1 = 2.0 - y2;
            const double b2 = y12 * (3.0 + y2);
            const double y122 = y12 * y12;
            const double b4 = y122 * y12;
            const double b3 = b4 + y122;
            y = xmax * xmax;
            const double grej = 1.0 + (y * y * b4 - xmin * xmin * xmin * b3 + y * b2 - xmin * b1) * beta2;
            double z;
            do {
                const double r0 = prn(seed);
                x = xmin * xmax / (xmin * (1.0 - r0) + xmax * r0);
                y = x * x;
                z = 1.0 + (y * y * b4 - x * y * b3 + y * b2 - x * b1) * beta2;
            } while (grej * prn(seed) > z);
        }
        const double dk = x * kin;
        const double totalE = kin + kMassElectronEv;
        const double dp = std::sqrt(dk * (dk + 2.0 * kMassElectronEv));
        const double p0 = std::sqrt(kin * (kin + 2.0 * kMassElectronEv));
        const double cost = std::min(1.0, dk * (totalE + kMassElectronEv) / (dp * p0));
        const double phi = 2.0 * kPi * prn(seed);
        ChargedSecondary d;
        d.kind = ChargedSecondary::Kind::Electron;
        d.energy = dk;
        d.u = rotateDirection(u, cost, phi);
        out.push_back(d);
        Vec3 fp = u * p0 - d.u * dp;
        const double norm = std::sqrt(fp.x * fp.x + fp.y * fp.y + fp.z * fp.z);
        if (norm > 0.0) u = fp * (1.0 / norm);
        energy -= dk;
        return step;
    }
    if (pick < sigmaD + sigmaB) {
        const double kc = std::min(t.bremCut / energy, 1.0);
        const double kappa = sampleBremKappa(t, energy, kc, seed);
        const double w = kappa * energy;
        if (w >= t.bremCut) {
            ChargedSecondary g;
            g.kind = ChargedSecondary::Kind::Photon;
            g.energy = w;
            const double tau = energy / kMassElectronEv;
            const double gam = tau + 1.0;
            const double beta = std::sqrt(tau * (tau + 2.0)) / gam;
            double cost;
            const double rj = prn(seed);
            cost = (beta + 2.0 * rj - 1.0) / (1.0 + beta * (2.0 * rj - 1.0));
            g.u = rotateDirection(u, std::clamp(cost, -1.0, 1.0), 2.0 * kPi * prn(seed));
            out.push_back(g);
            energy -= w;
            if (energy <= t.lowEnergy) {
                step.deposit += energy;
                step.stopped = true;
                step.annihilatedAtRest = positron;
                energy = 0.0;
            }
        }
        return step;
    }
    const double tau = energy / kMassElectronEv;
    const double gam = tau + 1.0;
    const double tau2 = tau + 2.0;
    const double sqgrate = std::sqrt(tau / tau2) * 0.5;
    const double sqg2m1 = std::sqrt(tau * tau2);
    const double epsilmin = 0.5 - sqgrate;
    const double epsilmax = 0.5 + sqgrate;
    const double epsilqot = epsilmax / epsilmin;
    double epsil;
    double greject;
    do {
        epsil = epsilmin * std::exp(std::log(epsilqot) * prn(seed));
        greject = 1.0 - epsil + (2.0 * gam * epsil - 1.0) / (epsil * tau2 * tau2);
    } while (greject < prn(seed));
    double cost = (epsil * tau2 - 1.0) / (epsil * sqg2m1);
    cost = std::clamp(cost, -1.0, 1.0);
    const double total = energy + 2.0 * kMassElectronEv;
    ChargedSecondary g1;
    g1.kind = ChargedSecondary::Kind::Photon;
    g1.energy = epsil * total;
    g1.u = rotateDirection(u, cost, 2.0 * kPi * prn(seed));
    ChargedSecondary g2;
    g2.kind = ChargedSecondary::Kind::Photon;
    g2.energy = (1.0 - epsil) * total;
    const double p = std::sqrt(energy * (energy + 2.0 * kMassElectronEv));
    Vec3 d = u * p - g1.u * g1.energy;
    const double norm = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    g2.u = norm > 0.0 ? d * (1.0 / norm) : u;
    out.push_back(g1);
    out.push_back(g2);
    energy = 0.0;
    step.stopped = true;
    return step;
}

}
