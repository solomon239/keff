#include "transport/Bremsstrahlung.h"

#include <algorithm>
#include <cmath>

namespace keff::transport {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kAvogadro = 0.602214076;

int lowerBoundIndexPtr(const double* first, std::size_t n, double value) {
    if (n == 0) return -1;
    if (first[0] == value) return 0;
    return static_cast<int>(std::lower_bound(first, first + n, value) - first) - 1;
}

double sternheimerAdjustment(const std::vector<double>& f, const std::vector<double>& ebSq, double epSq, double nConduction, double logI, double tol, int maxIter) {
    const std::size_t n = f.size();
    double rho = 2.0;
    int iter;
    for (iter = 0; iter < maxIter; ++iter) {
        const double rho0 = rho;
        double g = 0.0;
        double gp = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double erSq = ebSq[i] * rho * rho + 2.0 / 3.0 * f[i] * epSq;
            g += f[i] * std::log(erSq);
            gp += ebSq[i] * f[i] * rho / erSq;
        }
        if (nConduction > 0.0) g += nConduction * std::log(nConduction * epSq);
        rho -= (g - 2.0 * logI) / (2.0 * gp);
        if (rho < 0.0) rho = rho0 / 2.0;
        if (std::abs(rho - rho0) / rho0 < tol) break;
    }
    if (iter >= maxIter) rho = 1.0e-6;
    return rho;
}

double densityEffect(const std::vector<double>& f, const std::vector<double>& ebSq, double epSq, double nConduction, double rho, double E, double tol, int maxIter) {
    const std::size_t n = f.size();
    const double betaSq = E * (E + 2.0 * kMassElectronEv) / ((E + kMassElectronEv) * (E + kMassElectronEv));
    double beta0Sq = 0.0;
    if (nConduction == 0.0) {
        for (std::size_t i = 0; i < n; ++i) beta0Sq += f[i] * epSq / (ebSq[i] * rho * rho);
        beta0Sq = 1.0 / (1.0 + beta0Sq);
    }
    double delta = 0.0;
    if (betaSq < beta0Sq) return delta;
    double wSq = E / kMassElectronEv * (E / kMassElectronEv + 2);
    int iter;
    for (iter = 0; iter < maxIter; ++iter) {
        const double wSq0 = wSq;
        double g = 0.0;
        double gp = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double c = ebSq[i] * rho * rho / epSq + wSq;
            g += f[i] / c;
            gp -= f[i] / (c * c);
        }
        g += nConduction / wSq;
        gp -= nConduction / (wSq * wSq);
        wSq -= (g + 1.0 - 1.0 / betaSq) / gp;
        if (wSq < 0.0) wSq = wSq0 / 2.0;
        if (std::abs(wSq - wSq0) / wSq0 < tol) break;
    }
    if (iter >= maxIter) return delta;
    for (std::size_t i = 0; i < n; ++i) {
        const double lSq = ebSq[i] * rho * rho / epSq + 2.0 / 3.0 * f[i];
        delta += f[i] * std::log((lSq + wSq) / lSq);
    }
    if (nConduction > 0.0) delta += nConduction * std::log((nConduction + wSq) / nConduction);
    return delta - wSq * (1.0 - betaSq);
}

void collisionStoppingPower(const std::vector<BremsstrahlungComponent>& components, double massDensityGcc, const BremsstrahlungGrid& grid, bool positron, std::vector<double>& sCol) {
    double electronDensity = 0.0;
    double logI = 0.0;
    double nConduction = 0.0;
    std::vector<double> f;
    std::vector<double> ebSq;
    for (const BremsstrahlungComponent& c : components) {
        const PhotonInteraction& elm = *c.element;
        electronDensity += c.atomDensity * elm.Z;
        logI += c.atomDensity * elm.Z * std::log(elm.meanExcitationEnergy());
        const std::vector<double>& ne = elm.electronsPerShell();
        const std::vector<double>& ie = elm.ionizationEnergy();
        for (std::size_t j = 0; j < ne.size(); ++j) {
            if (ne[j] < 0) {
                nConduction -= ne[j] * c.atomDensity;
                continue;
            }
            ebSq.push_back(ie[j] * ie[j]);
            f.push_back(ne[j] * c.atomDensity);
        }
    }
    logI /= electronDensity;
    nConduction /= electronDensity;
    for (double& fi : f) fi /= electronDensity;

    const double density = massDensityGcc;
    const double massDensity = density * kAvogadro;
    const double epSq = kPlanckCEvAngstrom * kPlanckCEvAngstrom * kPlanckCEvAngstrom * kAvogadro * electronDensity * density /
                        (2.0 * kPi * kPi * kInverseFineStructure * kMassElectronEv * massDensity);
    const double rho = sternheimerAdjustment(f, ebSq, epSq, nConduction, logI, 1.0e-6, 100);
    constexpr double cmPerAngstrom = 1.0e-8;
    const double re = cmPerAngstrom * kPlanckCEvAngstrom / (2.0 * kPi * kInverseFineStructure * kMassElectronEv);
    constexpr double barnPerCmSq = 1.0e24;
    const double c = barnPerCmSq * 2.0 * kPi * re * re * kMassElectronEv * electronDensity;

    sCol.assign(grid.energy.size(), 0.0);
    for (std::size_t i = 0; i < grid.energy.size(); ++i) {
        const double E = grid.energy[i];
        const double delta = densityEffect(f, ebSq, epSq, nConduction, rho, E, 1.0e-6, 100);
        const double betaSq = E * (E + 2.0 * kMassElectronEv) / ((E + kMassElectronEv) * (E + kMassElectronEv));
        const double tau = E / kMassElectronEv;
        double F;
        if (positron) {
            const double t = tau + 2.0;
            F = std::log(4.0) - (betaSq / 12.0) * (23.0 + 14.0 / t + 10.0 / (t * t) + 4.0 / (t * t * t));
        } else {
            F = (1.0 - betaSq) * (1.0 + tau * tau / 8.0 - (2.0 * tau + 1.0) * std::log(2.0));
        }
        sCol[i] = c / betaSq * (2.0 * (std::log(E) - logI) + std::log(1.0 + tau / 2.0) + F - delta);
    }
}

}

void spline(int n, const double x[], const double y[], double z[]) {
    std::vector<double> cNew(static_cast<std::size_t>(n - 1));
    cNew[0] = 0.0;
    z[0] = 0.0;
    z[n - 1] = 0.0;
    for (int i = 1; i < n - 1; i++) {
        const double a = x[i] - x[i - 1];
        const double c = x[i + 1] - x[i];
        const double b = 2.0 * (a + c);
        const double d = 6.0 * ((y[i + 1] - y[i]) / c - (y[i] - y[i - 1]) / a);
        cNew[static_cast<std::size_t>(i)] = c / (b - a * cNew[static_cast<std::size_t>(i) - 1]);
        z[i] = (d - a * z[i - 1]) / (b - a * cNew[static_cast<std::size_t>(i) - 1]);
    }
    for (int i = n - 2; i >= 0; i--) z[i] = z[i] - cNew[static_cast<std::size_t>(i)] * z[i + 1];
}

double splineIntegrate(int n, const double x[], const double y[], const double z[], double xa, double xb) {
    int ia = n - 1;
    while (--ia) {
        if (xa >= x[ia]) break;
    }
    int ib = n - 1;
    while (--ib) {
        if (xb >= x[ib]) break;
    }
    double s = 0.0;
    for (int i = ia; i <= ib; i++) {
        double h = x[i + 1] - x[i];
        const double b = (y[i + 1] - y[i]) / h - (h / 6.0) * (z[i + 1] + 2.0 * z[i]);
        const double c = z[i] / 2.0;
        const double d = (z[i + 1] - z[i]) / (h * 6.0);
        if (i == ia) {
            const double r = xa - x[ia];
            s = s - (y[i] * r + b / 2.0 * r * r + c / 3.0 * r * r * r + d / 4.0 * r * r * r * r);
        }
        if (i == ib) h = xb - x[ib];
        s = s + y[i] * h + b / 2.0 * h * h + c / 3.0 * h * h * h + d / 4.0 * h * h * h * h;
    }
    return s;
}

std::unique_ptr<MaterialBremsstrahlung> buildMaterialBremsstrahlung(const std::vector<BremsstrahlungComponent>& components, double massDensity, const BremsstrahlungGrid& grid) {
    auto ttb = std::make_unique<MaterialBremsstrahlung>();
    const std::size_t nK = grid.photonEnergy.size();
    const std::size_t nE = grid.energy.size();

    for (int particle = 0; particle < 2; ++particle) {
        BremsstrahlungData& out = particle == 0 ? ttb->electron : ttb->positron;
        const bool positron = particle == 1;
        out.pdf.assign(nE * nE, 0.0);
        out.cdf.assign(nE * nE, 0.0);
        out.yield.assign(nE, 0.0);

        std::vector<double> stoppingCollision;
        std::vector<double> stoppingRadiative(nE, 0.0);
        std::vector<double> dcs(nE * nK, 0.0);
        double zEqSq = 0.0;
        double sumDensity = 0.0;

        collisionStoppingPower(components, massDensity, grid, positron, stoppingCollision);

        for (const BremsstrahlungComponent& c : components) {
            const PhotonInteraction& elm = *c.element;
            zEqSq += c.atomDensity * elm.Z * elm.Z;
            sumDensity += c.atomDensity;
            const double weight = c.atomDensity * elm.Z * elm.Z;
            const std::vector<double>& d = elm.dcs();
            for (std::size_t i = 0; i < nE * nK; ++i) dcs[i] += weight * d[i];
            const std::vector<double>& sr = elm.stoppingPowerRadiative();
            for (std::size_t i = 0; i < nE; ++i) stoppingRadiative[i] += c.atomDensity * sr[i];
        }
        zEqSq /= sumDensity;

        if (positron) {
            for (std::size_t i = 0; i < nE; ++i) {
                const double t = std::log(1.0 + 1.0e6 * grid.energy[i] / (zEqSq * kMassElectronEv));
                const double r = 1.0 - std::exp(-1.2359e-1 * t + 6.1274e-2 * std::pow(t, 2) - 3.1516e-2 * std::pow(t, 3) + 7.7446e-3 * std::pow(t, 4) -
                                                1.0595e-3 * std::pow(t, 5) + 7.0568e-5 * std::pow(t, 6) - 1.808e-6 * std::pow(t, 7));
                stoppingRadiative[i] *= r;
                for (std::size_t k = 0; k < nK; ++k) dcs[i * nK + k] *= r;
            }
        }

        std::vector<double> stoppingPower(nE);
        for (std::size_t i = 0; i < nE; ++i) stoppingPower[i] = stoppingCollision[i] + stoppingRadiative[i];

        std::vector<double> f(nE, 0.0);
        std::vector<double> z(nE, 0.0);
        for (std::size_t i = 0; i + 1 < nE; ++i) {
            const double w = grid.energy[i];
            for (std::size_t j = i; j < nE; ++j) {
                const double e = grid.energy[j];
                const double k = w / e;
                const int ik = lowerBoundIndexPtr(grid.photonEnergy.data(), nK, k);
                const std::size_t iks = static_cast<std::size_t>(ik);
                const double kL = grid.photonEnergy[iks];
                const double kR = grid.photonEnergy[iks + 1];
                const double xL = dcs[j * nK + iks];
                const double xR = dcs[j * nK + iks + 1];
                const double x = xL + (k - kL) * (xR - xL) / (kR - kL);
                const double betaSq = e * (e + 2.0 * kMassElectronEv) / ((e + kMassElectronEv) * (e + kMassElectronEv));
                f[j] = x / (betaSq * stoppingPower[j] * w);
            }
            const int n = static_cast<int>(nE - i);
            if (n > 2) {
                spline(n, &grid.energy[i], &f[i], &z[i]);
                double c = 0.0;
                for (std::size_t j = i; j + 1 < nE; ++j) {
                    c += splineIntegrate(n, &grid.energy[i], &f[i], &z[i], grid.energy[j], grid.energy[j + 1]);
                    out.pdf[(j + 1) * nE + i] = c;
                }
            } else {
                const double eL = std::log(grid.energy[i]);
                const double eR = std::log(grid.energy[i + 1]);
                const double xL = std::log(f[i]);
                const double xR = std::log(f[i + 1]);
                out.pdf[(i + 1) * nE + i] = 0.5 * (eR - eL) * (std::exp(eL + xL) + std::exp(eR + xR));
            }
        }

        for (std::size_t j = 1; j < nE; ++j) {
            out.pdf[j * nE + j] = std::exp(-500.0);
            double c = 0.0;
            for (std::size_t i = 0; i < j; ++i) {
                const double wL = std::log(grid.energy[i]);
                const double wR = std::log(grid.energy[i + 1]);
                const double xL = std::log(out.pdf[j * nE + i]);
                const double xR = std::log(out.pdf[j * nE + i + 1]);
                const double beta = (xR - xL) / (wR - wL);
                const double a = beta + 1.0;
                c += std::exp(wL + xL) / a * std::expm1(a * (wR - wL));
                out.cdf[j * nE + i + 1] = c;
            }
            out.yield[j] = c;
        }
        for (double& y : out.yield) y = y > 0.0 ? std::log(y) : -500.0;
    }
    return ttb;
}

void materialStoppingPowers(const std::vector<BremsstrahlungComponent>& components, double massDensity, const BremsstrahlungGrid& grid, bool positron, std::vector<double>& collision,
                            std::vector<double>& radiative, std::vector<double>& dcsWeighted) {
    const std::size_t nK = grid.photonEnergy.size();
    const std::size_t nE = grid.energy.size();
    collisionStoppingPower(components, massDensity, grid, positron, collision);
    radiative.assign(nE, 0.0);
    dcsWeighted.assign(nE * nK, 0.0);
    double zEqSq = 0.0;
    double sumDensity = 0.0;
    for (const BremsstrahlungComponent& c : components) {
        const PhotonInteraction& elm = *c.element;
        zEqSq += c.atomDensity * elm.Z * elm.Z;
        sumDensity += c.atomDensity;
        const std::vector<double>& d = elm.dcs();
        for (std::size_t i = 0; i < nE * nK; ++i) dcsWeighted[i] += c.atomDensity * elm.Z * elm.Z * d[i];
        const std::vector<double>& sr = elm.stoppingPowerRadiative();
        for (std::size_t i = 0; i < nE; ++i) radiative[i] += c.atomDensity * sr[i];
    }
    zEqSq /= sumDensity;
    if (!positron) return;
    for (std::size_t i = 0; i < nE; ++i) {
        const double t = std::log(1.0 + 1.0e6 * grid.energy[i] / (zEqSq * kMassElectronEv));
        const double r = 1.0 - std::exp(-1.2359e-1 * t + 6.1274e-2 * std::pow(t, 2) - 3.1516e-2 * std::pow(t, 3) + 7.7446e-3 * std::pow(t, 4) -
                                        1.0595e-3 * std::pow(t, 5) + 7.0568e-5 * std::pow(t, 6) - 1.808e-6 * std::pow(t, 7));
        radiative[i] *= r;
        for (std::size_t k = 0; k < nK; ++k) dcsWeighted[i * nK + k] *= r;
    }
}

void thickTargetBremsstrahlung(const MaterialBremsstrahlung& data, const BremsstrahlungGrid& grid, bool positron, double energy, double photonCutoff, std::uint64_t* seed,
                               std::vector<double>& emitted) {
    if (energy < photonCutoff) return;
    const BremsstrahlungData& mat = positron ? data.positron : data.electron;
    const std::size_t nE = grid.energy.size();
    const double e = std::log(energy);
    int j = lowerBoundIndexPtr(grid.energy.data(), nE, e);
    if (j == static_cast<int>(nE) - 1) --j;
    const std::size_t js = static_cast<std::size_t>(j);
    const double eL = grid.energy[js];
    const double eR = grid.energy[js + 1];
    const double yL = mat.yield[js];
    const double yR = mat.yield[js + 1];
    const double f = (e - eL) / (eR - eL);
    const double y = std::exp(yL + (yR - yL) * f);
    const int n = static_cast<int>(y + prn(seed));
    if (n == 0) return;

    double radiated = 0.0;
    double cMax;
    std::size_t iE;
    if (prn(seed) <= f || j == 0) {
        iE = js + 1;
        const double pL = mat.pdf[iE * nE + iE - 1];
        const double pR = mat.pdf[iE * nE + iE];
        const double cL = mat.cdf[iE * nE + iE - 1];
        const double a = std::log(pR / pL) / (eR - eL) + 1.0;
        cMax = cL + std::exp(eL) * pL / a * (std::exp(a * (e - eL)) - 1.0);
    } else {
        iE = js;
        cMax = mat.cdf[iE * nE + iE];
    }

    for (int i = 0; i < n; ++i) {
        const double c = prn(seed) * cMax;
        const std::size_t iW = static_cast<std::size_t>(lowerBoundIndexPtr(&mat.cdf[iE * nE], iE, c));
        const double wL = grid.energy[iW];
        const double wR = grid.energy[iW + 1];
        const double pL = mat.pdf[iE * nE + iW];
        const double pR = mat.pdf[iE * nE + iW + 1];
        const double cL = mat.cdf[iE * nE + iW];
        const double a = std::log(pR / pL) / (wR - wL) + 1.0;
        double w = std::exp(wL) * std::pow(a * (c - cL) / (std::exp(wL) * pL) + 1.0, 1.0 / a);
        if (w > photonCutoff) {
            if (radiated + w > energy) w = energy - radiated;
            emitted.push_back(w);
            radiated += w;
        }
    }
}

}
