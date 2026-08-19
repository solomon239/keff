#include "transport/PhotonData.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

namespace keff::transport {

namespace {

const char* const kSubshells[] = {"K", "L1", "L2", "L3", "M1", "M2", "M3", "M4", "M5", "N1", "N2", "N3", "N4", "N5", "N6", "N7", "O1", "O2", "O3",
    "O4", "O5", "O6", "O7", "O8", "O9", "P1", "P2", "P3", "P4", "P5", "P6", "P7", "P8", "P9", "P10", "P11", "Q1", "Q2", "Q3"};
constexpr std::size_t kSubshellCount = sizeof(kSubshells) / sizeof(kSubshells[0]);

constexpr double kRelPrecision = 1e-5;

constexpr double kPairR[] = {122.81, 73.167, 69.228, 67.301, 64.696, 61.228, 57.524, 54.033, 50.787, 47.851, 46.373, 45.401, 44.503, 43.815, 43.074,
    42.321, 41.586, 40.953, 40.524, 40.256, 39.756, 39.144, 38.462, 37.778, 37.174, 36.663, 35.986, 35.317, 34.688, 34.197, 33.786, 33.422, 33.068,
    32.740, 32.438, 32.143, 31.884, 31.622, 31.438, 31.142, 30.950, 30.758, 30.561, 30.285, 30.097, 29.832, 29.581, 29.411, 29.247, 29.085, 28.930,
    28.721, 28.580, 28.442, 28.312, 28.139, 27.973, 27.819, 27.675, 27.496, 27.285, 27.093, 26.911, 26.705, 26.516, 26.304, 26.108, 25.929, 25.730,
    25.577, 25.403, 25.245, 25.100, 24.941, 24.790, 24.655, 24.506, 24.391, 24.262, 24.145, 24.039, 23.922, 23.813, 23.712, 23.621, 23.523, 23.430,
    23.331, 23.238, 23.139, 23.048, 22.967, 22.833, 22.694, 22.624, 22.545, 22.446, 22.358, 22.264};

int upperBoundIndex(const std::vector<double>& x, double value) {
    return static_cast<int>(std::upper_bound(x.begin(), x.end(), value) - x.begin()) - 1;
}

std::vector<double> logWithFloor(const std::vector<double>& v, double limit) {
    std::vector<double> out(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) out[i] = v[i] > limit ? std::log(v[i]) : -900.0;
    return out;
}

}

namespace photon_detail {

double comptonProfileTailIntegral(double pz, double pzLast, double profileLast, double slope) {
    return profileLast * std::expm1(slope * (pz - pzLast)) / slope;
}

double invertComptonProfileTail(double integral, double pzLast, double profileLast, double slope) {
    return pzLast + std::log1p(slope * integral / profileLast) / slope;
}

double comptonEnergyRatio(double alpha, double mu, double pz) {
    if (pz == 0.0) return 1.0 / (1.0 + alpha * (1.0 - mu));
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double eps = std::numeric_limits<double>::epsilon();
    const double momentum = pz / kInverseFineStructure;
    const double momentumSq = momentum * momentum;
    const double f = 1.0 + alpha * (1.0 - mu);
    const double a = momentumSq - f * f;
    const double b = 2.0 * (f - momentumSq * mu);
    const double c = momentumSq - 1.0;
    double discriminant = b * b - 4.0 * a * c;
    const double tolerance = 16.0 * eps * (b * b + std::abs(4.0 * a * c));
    if (discriminant < -tolerance) return nan;
    discriminant = std::max(0.0, discriminant);
    double root1, root2;
    if (std::abs(a) < 1.0e-14 * (std::abs(b) + std::abs(c))) {
        if (b == 0.0) return nan;
        root1 = -c / b;
        root2 = root1;
    } else {
        const double sq = std::sqrt(discriminant);
        const double q = -0.5 * (b + std::copysign(sq, b));
        root1 = q / a;
        root2 = q == 0.0 ? (-b + sq) / (2.0 * a) : c / q;
    }
    double rootMin = std::numeric_limits<double>::infinity();
    double rootMax = -std::numeric_limits<double>::infinity();
    if (std::isfinite(root1) && root1 > 0.0) {
        rootMin = root1;
        rootMax = root1;
    }
    if (std::isfinite(root2) && root2 > 0.0) {
        rootMin = std::min(rootMin, root2);
        rootMax = std::max(rootMax, root2);
    }
    if (!std::isfinite(rootMin)) return nan;
    const double ratio = pz < 0.0 ? rootMin : rootMax;
    const double freeRatio = 1.0 / f;
    const double tol = 16.0 * eps * std::max(1.0, freeRatio);
    if ((pz < 0.0 && ratio > freeRatio + tol) || (pz > 0.0 && ratio < freeRatio - tol)) return nan;
    return ratio;
}

}

std::pair<double, double> kleinNishina(double alpha, std::uint64_t* seed) {
    double alphaOut, mu;
    const double beta = 1.0 + 2.0 * alpha;
    if (alpha < 3.0) {
        const double t = beta / (beta + 8.0);
        double x;
        while (true) {
            if (prn(seed) < t) {
                const double r = uniform(0.0, 2.0, seed);
                x = 1.0 + alpha * r;
                if (prn(seed) < 4.0 / x * (1.0 - 1.0 / x)) {
                    mu = 1 - r;
                    break;
                }
            } else {
                x = beta / (1.0 + 2.0 * alpha * prn(seed));
                mu = 1.0 + (1.0 - x) / alpha;
                if (prn(seed) < 0.5 * (mu * mu + 1.0 / x)) break;
            }
        }
        alphaOut = alpha / x;
    } else {
        const double gamma = 1.0 - std::pow(beta, -2);
        const double s = prn(seed) * (4.0 / alpha + 0.5 * gamma + (1.0 - (1.0 + beta) / (alpha * alpha)) * std::log(beta));
        if (s <= 2.0 / alpha) alphaOut = alpha / (1.0 + 2.0 * alpha * prn(seed));
        else if (s <= 4.0 / alpha) alphaOut = alpha * (1.0 + 2.0 * alpha * prn(seed)) / beta;
        else if (s <= 4.0 / alpha + 0.5 * gamma) alphaOut = alpha * std::sqrt(1.0 - gamma * prn(seed));
        else alphaOut = alpha / std::pow(beta, prn(seed));
        mu = 1.0 + 1.0 / alpha - 1.0 / alphaOut;
    }
    return {alphaOut, mu};
}

std::unique_ptr<PhotonInteraction> PhotonInteraction::load(const std::string& path, const std::string& name, BremsstrahlungGrid* grid, double photonCutoff) {
    h5::Handle file = h5::openFile(path);
    h5::Handle group = h5::openGroup(file, name);
    auto p = std::make_unique<PhotonInteraction>();
    p->name = name;
    p->Z = h5::attrInt(group, "Z");
    p->energy_ = h5::readVector(group, "energy");
    const std::size_t nE = p->energy_.size();

    {
        h5::Handle g = h5::openGroup(group, "coherent");
        p->coherent_ = h5::readVector(g, "xs");
        h5::Handle d = h5::openDataset(g, "integrated_scattering_factor");
        p->coherentIntFormFactor_ = std::make_unique<Tabulated1D>(d);
    }
    {
        h5::Handle g = h5::openGroup(group, "incoherent");
        p->incoherent_ = h5::readVector(g, "xs");
        h5::Handle d = h5::openDataset(g, "scattering_factor");
        p->incoherentFormFactor_ = std::make_unique<Tabulated1D>(d);
    }
    std::vector<double> pairElectron(nE, 0.0), pairNuclear(nE, 0.0);
    if (h5::exists(group, "pair_production_electron")) {
        h5::Handle g = h5::openGroup(group, "pair_production_electron");
        pairElectron = h5::readVector(g, "xs");
    }
    if (h5::exists(group, "pair_production_nuclear")) {
        h5::Handle g = h5::openGroup(group, "pair_production_nuclear");
        pairNuclear = h5::readVector(g, "xs");
    }
    {
        h5::Handle g = h5::openGroup(group, "photoelectric");
        p->photoelectricTotal_ = h5::readVector(g, "xs");
    }

    h5::Handle sub = h5::openGroup(group, "subshells");
    const std::vector<std::string> designators = h5::attrStrings(sub, "designators");
    const std::size_t nShell = designators.size();
    if (nShell == 0) throw std::runtime_error("Photoatomic data for " + name + " does not have subshell data.");
    p->shells_.resize(nShell);
    p->shellXs_.assign(nShell, std::vector<double>(nE, 0.0));

    std::map<int, int> shellMap;
    for (std::size_t i = 0; i < nShell; ++i) {
        int j = 1;
        for (std::size_t k = 0; k < kSubshellCount; ++k, ++j) {
            if (designators[i] == kSubshells[k]) {
                shellMap[j] = static_cast<int>(i);
                p->shells_[i].indexSubshell = j;
                break;
            }
        }
    }
    shellMap[0] = -1;

    for (std::size_t i = 0; i < nShell; ++i) {
        Shell& shell = p->shells_[i];
        h5::Handle tg = h5::openGroup(sub, designators[i]);
        if (h5::hasAttribute(tg, "binding_energy")) {
            p->hasAtomicRelaxation_ = true;
            shell.bindingEnergy = h5::attrDouble(tg, "binding_energy");
        }
        h5::Handle xsd = h5::openDataset(tg, "xs");
        shell.threshold = h5::attrInt(xsd, "threshold_idx");
        const std::vector<double> xs = h5::readVector(tg, "xs");
        for (std::size_t k = 0; k < xs.size() && static_cast<std::size_t>(shell.threshold) + k < nE; ++k)
            p->shellXs_[i][static_cast<std::size_t>(shell.threshold) + k] = xs[k] > 0 ? std::log(xs[k]) : 0.0;
        if (h5::exists(tg, "transitions")) {
            const h5::Array m = h5::readDataset(tg, "transitions");
            if (m.rows() > 0) {
                double norm = 0.0;
                for (std::size_t j = 0; j < m.rows(); ++j) norm += m.at(j, 3);
                shell.transitions.resize(m.rows());
                for (std::size_t j = 0; j < m.rows(); ++j) {
                    Transition& t = shell.transitions[j];
                    t.primary = shellMap.at(static_cast<int>(std::lround(m.at(j, 0))));
                    t.secondary = shellMap.at(static_cast<int>(std::lround(m.at(j, 1))));
                    t.energy = m.at(j, 2);
                    t.probability = m.at(j, 3) / norm;
                }
            }
        }
    }

    h5::Handle cp = h5::openGroup(group, "compton_profiles");
    p->electronPdf_ = h5::readVector(cp, "num_electrons");
    double total = 0.0;
    for (double v : p->electronPdf_) total += v;
    for (double& v : p->electronPdf_) v /= total;
    p->bindingEnergy_ = h5::readVector(cp, "binding_energy");
    const h5::Array J = h5::readDataset(cp, "J");
    p->profilePz_ = h5::readVector(cp, "pz");

    if (p->hasAtomicRelaxation_) {
        auto isClose = [](double a, double b) { return std::abs(a - b) / a < kRelPrecision; };
        p->subshellMap_.assign(p->bindingEnergy_.size(), -1);
        for (std::size_t i = 0; i < p->bindingEnergy_.size(); ++i) {
            const double eb = p->bindingEnergy_[i];
            if (i < nShell && isClose(eb, p->shells_[i].bindingEnergy)) {
                p->subshellMap_[i] = static_cast<int>(i);
            } else {
                for (std::size_t j = 0; j < nShell; ++j) {
                    if (isClose(eb, p->shells_[j].bindingEnergy)) {
                        p->subshellMap_[i] = static_cast<int>(j);
                        break;
                    }
                }
            }
        }
    }

    const std::size_t nProfile = p->profilePz_.size();
    const std::size_t nShellCompton = J.rows();
    if (nProfile < 2) throw std::runtime_error("At least two points are required in a Compton profile.");
    if (nShellCompton > kSubshellCount) throw std::runtime_error("Photoatomic data for element " + name + " has more Compton profiles than supported electron subshells.");
    p->profilePdf_.assign(nShellCompton, std::vector<double>(nProfile));
    p->profileCdf_.assign(nShellCompton, std::vector<double>(nProfile, 0.0));
    p->profileTailSlope_.assign(nShellCompton, 0.0);
    p->profileNegativeMass_.assign(nShellCompton, 0.0);
    for (std::size_t i = 0; i < nShellCompton; ++i) {
        for (std::size_t j = 0; j < nProfile; ++j) p->profilePdf_[i][j] = J.at(i, j);
        double c = 0.0;
        for (std::size_t j = 0; j + 1 < nProfile; ++j) {
            c += 0.5 * (p->profilePz_[j + 1] - p->profilePz_[j]) * (p->profilePdf_[i][j] + p->profilePdf_[i][j + 1]);
            p->profileCdf_[i][j + 1] = c;
        }
        const double pzLast = p->profilePz_[nProfile - 1];
        const double pzPrev = p->profilePz_[nProfile - 2];
        const double profileLast = p->profilePdf_[i][nProfile - 1];
        const double profilePrev = p->profilePdf_[i][nProfile - 2];
        if (!(pzLast > pzPrev) || !(profileLast > 0.0) || !(profilePrev > 0.0))
            throw std::runtime_error("The final two points of the Compton profile for element " + name + " are not valid for extrapolation.");
        const double slope = std::log(profileLast / profilePrev) / (pzLast - pzPrev);
        if (!std::isfinite(slope) || slope >= 0.0)
            throw std::runtime_error("The final two values of the Compton profile for element " + name + " do not form a decreasing tail.");
        p->profileTailSlope_[i] = slope;
        const double norm = 2.0 * (c - profileLast / slope);
        if (!std::isfinite(norm) || norm <= 0.0) throw std::runtime_error("The Compton profile for element " + name + " has an invalid normalization.");
        for (std::size_t j = 0; j < nProfile; ++j) {
            p->profilePdf_[i][j] /= norm;
            p->profileCdf_[i][j] /= norm;
        }
    }
    for (std::size_t i = 0; i < nShellCompton; ++i) p->profileNegativeMass_[i] = p->comptonProfileCdf(static_cast<int>(i), kInverseFineStructure);

    if (grid) {
        h5::Handle rg = h5::openGroup(group, "bremsstrahlung");
        const h5::Array d = h5::readDataset(rg, "dcs");
        std::size_t nRows = d.rows(), nCols = d.cols();
        std::vector<double> dcs = d.data;
        std::vector<double> electronEnergy = h5::readVector(rg, "electron_energy");
        if (grid->photonEnergy.empty()) grid->photonEnergy = h5::readVector(rg, "photon_energy");
        p->nElectrons_ = h5::readVector(rg, "num_electrons");
        p->ionizationEnergy_ = h5::readVector(rg, "ionization_energy");
        p->meanExcitationEnergy_ = h5::attrDouble(rg, "I");
        if (photonCutoff > electronEnergy.front()) {
            const int iGrid = lowerBoundIndexExact(electronEnergy, photonCutoff);
            const std::size_t ig = static_cast<std::size_t>(iGrid);
            const double f = (std::log(photonCutoff) - std::log(electronEnergy[ig])) / (std::log(electronEnergy[ig + 1]) - std::log(electronEnergy[ig]));
            const std::size_t newRows = nRows - ig;
            std::vector<double> clipped(newRows * nCols);
            for (std::size_t i = 0; i < nCols; ++i) {
                clipped[i] = std::exp(std::log(dcs[ig * nCols + i]) + f * (std::log(dcs[(ig + 1) * nCols + i]) - std::log(dcs[ig * nCols + i])));
                for (std::size_t j = ig + 1; j < nRows; ++j) clipped[(j - ig) * nCols + i] = dcs[j * nCols + i];
            }
            dcs = std::move(clipped);
            std::vector<double> energies;
            energies.push_back(photonCutoff);
            for (std::size_t j = ig + 1; j < electronEnergy.size(); ++j) energies.push_back(electronEnergy[j]);
            electronEnergy = std::move(energies);
            nRows = newRows;
        }
        if (grid->energy.empty()) grid->energy = electronEnergy;
        p->dcs_ = std::move(dcs);
        p->dcsRows_ = nRows;
        p->dcsCols_ = nCols;
        p->stoppingPowerRadiative_.assign(grid->energy.size(), 0.0);
        for (std::size_t i = 0; i < grid->energy.size(); ++i) {
            double c = 0.0;
            for (std::size_t j = 0; j + 1 < grid->photonEnergy.size(); ++j)
                c += 0.5 * (p->dcs_[i * nCols + j + 1] + p->dcs_[i * nCols + j]) * (grid->photonEnergy[j + 1] - grid->photonEnergy[j]);
            const double e = grid->energy[i];
            const double betaSq = e * (e + 2.0 * kMassElectronEv) / ((e + kMassElectronEv) * (e + kMassElectronEv));
            p->stoppingPowerRadiative_[i] = static_cast<double>(p->Z) * p->Z / betaSq * e * c;
        }
    }

    p->pairProductionTotal_.resize(nE);
    for (std::size_t i = 0; i < nE; ++i) p->pairProductionTotal_[i] = pairNuclear[i] + pairElectron[i];

    const double limit = std::exp(-499.0);
    for (double& e : p->energy_) e = std::log(e);
    p->coherent_ = logWithFloor(p->coherent_, limit);
    p->incoherent_ = logWithFloor(p->incoherent_, limit);
    p->photoelectricTotal_ = logWithFloor(p->photoelectricTotal_, limit);
    p->pairProductionTotal_ = logWithFloor(p->pairProductionTotal_, limit);
    return p;
}

void PhotonInteraction::calculateXs(double energy, PhotonXs& xs) const {
    const int n = static_cast<int>(energy_.size());
    const double logE = std::log(energy);
    int i;
    if (logE <= energy_[0]) i = 0;
    else if (logE > energy_[static_cast<std::size_t>(n) - 1]) i = n - 2;
    else i = upperBoundIndex(energy_, logE);
    const std::size_t is = static_cast<std::size_t>(i);
    if (energy_[is] == energy_[is + 1]) ++i;
    const std::size_t k = static_cast<std::size_t>(i);
    const double f = (logE - energy_[k]) / (energy_[k + 1] - energy_[k]);
    xs.indexGrid = i;
    xs.interpFactor = f;
    xs.coherent = std::exp(coherent_[k] + f * (coherent_[k + 1] - coherent_[k]));
    xs.incoherent = std::exp(incoherent_[k] + f * (incoherent_[k + 1] - incoherent_[k]));
    xs.photoelectric = 0.0;
    for (const std::vector<double>& s : shellXs_) {
        if (s[k] != 0) xs.photoelectric += std::exp(s[k] + f * (s[k + 1] - s[k]));
    }
    xs.pairProduction = std::exp(pairProductionTotal_[k] + f * (pairProductionTotal_[k + 1] - pairProductionTotal_[k]));
    xs.total = xs.coherent + xs.incoherent + xs.photoelectric + xs.pairProduction;
    xs.lastEnergy = energy;
}

double PhotonInteraction::comptonProfileCdf(int shell, double pz) const {
    if (pz <= 0.0) return 0.0;
    const std::size_t s = static_cast<std::size_t>(shell);
    const std::size_t n = profilePz_.size();
    const double pzLast = profilePz_[n - 1];
    double c;
    if (pz >= pzLast) {
        c = profileCdf_[s][n - 1] + photon_detail::comptonProfileTailIntegral(pz, pzLast, profilePdf_[s][n - 1], profileTailSlope_[s]);
    } else {
        const std::size_t i = static_cast<std::size_t>(lowerBoundIndexExact(profilePz_, pz));
        const double pzL = profilePz_[i], pzR = profilePz_[i + 1];
        const double pL = profilePdf_[s][i], pR = profilePdf_[s][i + 1];
        const double cL = profileCdf_[s][i];
        const double slope = (pR - pL) / (pzR - pzL);
        const double delta = pz - pzL;
        c = cL + pL * delta + 0.5 * slope * delta * delta;
    }
    return std::min(0.5, c);
}

double PhotonInteraction::invertComptonProfileCdf(int shell, double c) const {
    const std::size_t s = static_cast<std::size_t>(shell);
    const std::size_t n = profilePz_.size();
    const double cLast = profileCdf_[s][n - 1];
    if (c >= cLast) return photon_detail::invertComptonProfileTail(c - cLast, profilePz_[n - 1], profilePdf_[s][n - 1], profileTailSlope_[s]);
    const std::size_t i = static_cast<std::size_t>(lowerBoundIndexExact(profileCdf_[s], c));
    const double pzL = profilePz_[i], pzR = profilePz_[i + 1];
    const double pL = profilePdf_[s][i], pR = profilePdf_[s][i + 1];
    const double cL = profileCdf_[s][i];
    if (pL == pR) return pzL + (c - cL) / pL;
    const double slope = (pR - pL) / (pzR - pzL);
    const double deltaC = c - cL;
    const double discriminant = pL * pL + 2.0 * slope * deltaC;
    const double denominator = pL + std::sqrt(std::max(0.0, discriminant));
    return pzL + 2.0 * deltaC / denominator;
}

PhotonInteraction::ShellKinematics PhotonInteraction::comptonShellKinematics(double alpha, double mu, double energy, int shell) const {
    ShellKinematics k;
    const double eb = bindingEnergy_[static_cast<std::size_t>(shell)];
    if (energy <= eb) return k;
    k.pzMax = -kInverseFineStructure * (eb - (energy - eb) * alpha * (1.0 - mu)) / std::sqrt(2.0 * energy * (energy - eb) * (1.0 - mu) + eb * eb);
    if (k.pzMax <= -kInverseFineStructure) return k;
    const double cNegative = profileNegativeMass_[static_cast<std::size_t>(shell)];
    k.cLimit = comptonProfileCdf(shell, std::abs(k.pzMax));
    k.profileMass = cNegative + std::copysign(k.cLimit, k.pzMax);
    return k;
}

bool PhotonInteraction::sampleComptonMomentum(double alpha, double mu, double energy, int shell, const ShellKinematics& k, double& energyOut, std::uint64_t* seed) const {
    const double cNegative = profileNegativeMass_[static_cast<std::size_t>(shell)];
    double pz;
    if (k.pzMax < 0.0) {
        const double c = k.cLimit + prn(seed) * k.profileMass;
        pz = -invertComptonProfileCdf(shell, c);
    } else {
        const double c = prn(seed) * k.profileMass;
        if (c < cNegative) pz = -invertComptonProfileCdf(shell, cNegative - c);
        else pz = invertComptonProfileCdf(shell, c - cNegative);
    }
    double ratio = photon_detail::comptonEnergyRatio(alpha, mu, pz);
    const double maxRatio = 1.0 - bindingEnergy_[static_cast<std::size_t>(shell)] / energy;
    if (!std::isfinite(ratio) || ratio <= 0.0) return false;
    const double tolerance = 16.0 * std::numeric_limits<double>::epsilon() * std::max(1.0, maxRatio);
    if (ratio > maxRatio + tolerance) return false;
    ratio = std::min(ratio, maxRatio);
    energyOut = ratio * energy;
    return prn(seed) <= ratio;
}

bool PhotonInteraction::comptonDopplerConditional(double alpha, double mu, double energy, double& energyOut, int& shell, std::uint64_t* seed) const {
    const std::size_t n = electronPdf_.size();
    std::vector<ShellKinematics> data(n);
    std::vector<double> cdf(n);
    double norm = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        data[i] = comptonShellKinematics(alpha, mu, energy, static_cast<int>(i));
        norm += electronPdf_[i] * data[i].profileMass;
        cdf[i] = norm;
    }
    if (norm == 0.0) return false;
    constexpr int maxSamples = 100000;
    for (int attempt = 0; attempt < maxSamples; ++attempt) {
        const double rn = prn(seed) * norm;
        std::size_t s;
        for (s = 0; s < n; ++s) {
            if (rn < cdf[s]) break;
        }
        s = std::min(s, n - 1);
        shell = static_cast<int>(s);
        if (sampleComptonMomentum(alpha, mu, energy, shell, data[s], energyOut, seed)) return true;
    }
    return false;
}

void PhotonInteraction::comptonDoppler(double alpha, double mu, double& energyOut, int& shell, std::uint64_t* seed) const {
    constexpr int fastSamples = 2;
    const double energy = alpha * kMassElectronEv;
    const std::size_t n = electronPdf_.size();
    std::size_t s = 0;
    for (int attempt = 0; attempt < fastSamples; ++attempt) {
        const double rn = prn(seed);
        double c = 0.0;
        for (s = 0; s < n; ++s) {
            c += electronPdf_[s];
            if (rn < c) break;
        }
        s = std::min(s, n - 1);
        const ShellKinematics k = comptonShellKinematics(alpha, mu, energy, static_cast<int>(s));
        if (k.profileMass <= 0.0) continue;
        if (prn(seed) >= k.profileMass) continue;
        if (sampleComptonMomentum(alpha, mu, energy, static_cast<int>(s), k, energyOut, seed)) {
            shell = static_cast<int>(s);
            return;
        }
    }
    shell = static_cast<int>(s);
    if (comptonDopplerConditional(alpha, mu, energy, energyOut, shell, seed)) return;
    energyOut = alpha / (1.0 + alpha * (1.0 - mu)) * kMassElectronEv;
}

void PhotonInteraction::comptonScatter(double alpha, bool doppler, double& alphaOut, double& mu, int& shell, std::uint64_t* seed) const {
    double formFactorXmax = 0.0;
    while (true) {
        const std::pair<double, double> kn = kleinNishina(alpha, seed);
        alphaOut = kn.first;
        mu = kn.second;
        const double x = kMassElectronEv / kPlanckCEvAngstrom * alpha * std::sqrt(0.5 * (1.0 - mu));
        const double formFactorX = (*incoherentFormFactor_)(x);
        if (formFactorXmax == 0.0) formFactorXmax = (*incoherentFormFactor_)(kMassElectronEv / kPlanckCEvAngstrom * alpha);
        if (prn(seed) < formFactorX / formFactorXmax) {
            if (doppler) {
                double eOut;
                comptonDoppler(alpha, mu, eOut, shell, seed);
                alphaOut = eOut / kMassElectronEv;
            } else {
                shell = -1;
            }
            break;
        }
    }
}

double PhotonInteraction::rayleighScatter(double alpha, std::uint64_t* seed) const {
    double mu;
    while (true) {
        const double x2Max = std::pow(kMassElectronEv / kPlanckCEvAngstrom * alpha, 2);
        const double fMax = (*coherentIntFormFactor_)(x2Max);
        const double F = prn(seed) * fMax;
        const std::vector<double>& x = coherentIntFormFactor_->x();
        const std::vector<double>& y = coherentIntFormFactor_->y();
        const int i = lowerBoundIndexExact(y, F);
        const std::size_t is = static_cast<std::size_t>(i);
        const double r = (F - y[is]) / (y[is + 1] - y[is]);
        const double x2 = x[is] + r * (x[is + 1] - x[is]);
        mu = 1.0 - 2.0 * x2 / x2Max;
        if (prn(seed) < 0.5 * (1.0 + mu * mu)) break;
    }
    return mu;
}

void PhotonInteraction::pairProduction(double alpha, double& eElectron, double& ePositron, double& muElectron, double& muPositron, std::uint64_t* seed) const {
    const double a = Z / kInverseFineStructure;
    const double a2 = a * a;
    const double c = a2 * (1.0 / (1.0 + a2) + 0.202059 + a2 * (-0.03693 + a2 * (0.00835 + a2 * (-0.00201 + a2 * (0.00049 + a2 * (-0.00012 + a2 * 0.00003))))));
    const double q = std::sqrt(2.0 / alpha);
    const double f = q * (-0.1774 - 12.10 * a + 11.18 * a2) + q * q * (8.523 + 73.26 * a - 44.41 * a2) + q * q * q * (-13.52 - 121.1 * a + 96.41 * a2) +
                     q * q * q * q * (8.946 + 62.05 * a - 63.41 * a2);
    const double rz = kPairR[Z];
    double b = 2.0 * rz / alpha;
    double t1 = 2.0 * std::log(1.0 + b * b);
    double t2 = b * std::atan(1.0 / b);
    double t3 = b * b * (4.0 - 4.0 * t2 - 3.0 * std::log(1.0 + 1.0 / (b * b)));
    const double t4 = 4.0 * std::log(rz) - 4.0 * c + f;
    const double phi1Max = 7.0 / 3.0 - t1 - 6.0 * t2 - t3 + t4;
    const double phi2Max = 11.0 / 6.0 - t1 - 3.0 * t2 + 0.5 * t3 + t4;
    const double u1 = 2.0 / 3.0 * std::pow(0.5 - 1.0 / alpha, 2) * phi1Max;
    const double u2 = phi2Max;
    double e;
    while (true) {
        const double rn = prn(seed);
        int i;
        if (prn(seed) < u1 / (u1 + u2)) {
            i = 1;
            e = rn >= 0.5 ? 0.5 + (0.5 - 1.0 / alpha) * std::pow(2.0 * rn - 1.0, 1.0 / 3.0) : 0.5 - (0.5 - 1.0 / alpha) * std::pow(1.0 - 2.0 * rn, 1.0 / 3.0);
        } else {
            i = 2;
            e = 1.0 / alpha + (0.5 - 1.0 / alpha) * 2.0 * rn;
        }
        b = rz / (2.0 * alpha * e * (1.0 - e));
        t1 = 2.0 * std::log(1.0 + b * b);
        t2 = b * std::atan(1.0 / b);
        t3 = b * b * (4.0 - 4.0 * t2 - 3.0 * std::log(1.0 + 1.0 / (b * b)));
        if (i == 1) {
            const double phi1 = 7.0 / 3.0 - t1 - 6.0 * t2 - t3 + t4;
            if (prn(seed) <= phi1 / phi1Max) break;
        } else {
            const double phi2 = 11.0 / 6.0 - t1 - 3.0 * t2 + 0.5 * t3 + t4;
            if (prn(seed) <= phi2 / phi2Max) break;
        }
    }
    eElectron = (alpha * e - 1.0) * kMassElectronEv;
    ePositron = (alpha * (1.0 - e) - 1.0) * kMassElectronEv;
    double beta = std::sqrt(eElectron * (eElectron + 2.0 * kMassElectronEv)) / (eElectron + kMassElectronEv);
    double rn = uniform(-1.0, 1.0, seed);
    muElectron = (rn + beta) / (rn * beta + 1.0);
    beta = std::sqrt(ePositron * (ePositron + 2.0 * kMassElectronEv)) / (ePositron + kMassElectronEv);
    rn = uniform(-1.0, 1.0, seed);
    muPositron = (rn + beta) / (rn * beta + 1.0);
}

int PhotonInteraction::samplePhotoelectricShell(const PhotonXs& xs, double target) const {
    const std::size_t k = static_cast<std::size_t>(xs.indexGrid);
    const double f = xs.interpFactor;
    double prob = 0.0;
    for (std::size_t i = 0; i < shellXs_.size(); ++i) {
        const std::vector<double>& s = shellXs_[i];
        if (s[k] == 0) continue;
        prob += std::exp(s[k] + f * (s[k + 1] - s[k]));
        if (prob > target) return static_cast<int>(i);
    }
    return -1;
}

void PhotonInteraction::atomicRelaxation(int shellIndex, double photonEnergy, double energyCutoff, std::uint64_t* seed, std::vector<RelaxationEvent>& events) const {
    if (!hasAtomicRelaxation_ || shells_[static_cast<std::size_t>(shellIndex)].bindingEnergy > photonEnergy) return;
    std::vector<int> holes;
    holes.push_back(shellIndex);
    while (!holes.empty()) {
        const int hole = holes.back();
        holes.pop_back();
        const Shell& shell = shells_[static_cast<std::size_t>(hole)];
        if (shell.bindingEnergy < energyCutoff) continue;
        if (shell.transitions.empty()) {
            events.push_back({false, shell.bindingEnergy});
            continue;
        }
        double c = -prn(seed);
        std::size_t t;
        for (t = 0; t < shell.transitions.size(); ++t) {
            c += shell.transitions[t].probability;
            if (c > 0) break;
        }
        t = std::min(t, shell.transitions.size() - 1);
        const Transition& tr = shell.transitions[t];
        holes.push_back(tr.primary);
        const bool auger = tr.secondary != -1;
        if (auger) holes.push_back(tr.secondary);
        if (tr.energy < energyCutoff) continue;
        events.push_back({auger, tr.energy});
    }
}

}
