#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "core/Math.h"
#include "transport/Bremsstrahlung.h"

namespace keff::transport::charged {

struct ElectronSpecies {
    std::vector<double> sColRestricted;
    std::vector<double> sRadRestricted;
    std::vector<double> sigmaDelta;
    std::vector<double> sigmaBrem;
    std::vector<double> sTotal;
    std::vector<double> sCollisionFull;
    std::vector<double> sRadiativeFull;
    std::vector<double> rangeRestricted;
    std::vector<double> csdaRange;
};

struct ElectronTables {
    std::vector<double> energy;
    std::vector<double> kappa;
    std::vector<double> dcsWeighted;
    ElectronSpecies species[2];
    double deltaCut = 0.0;
    double bremCut = 0.0;
    double electronDensity = 0.0;
    double radiationLength = 0.0;
    double massDensity = 0.0;
    double zzDensity = 0.0;
    double lowEnergy = 1000.0;
};

struct ChargedSecondary {
    enum class Kind { Electron, Positron, Photon };
    Kind kind = Kind::Photon;
    double energy = 0.0;
    Vec3 u;
};

struct ChargedStep {
    double length = 0.0;
    double deposit = 0.0;
    bool stopped = false;
    bool annihilatedAtRest = false;
    bool discrete = false;
};

std::unique_ptr<ElectronTables> buildElectronTables(const std::vector<BremsstrahlungComponent>& components, double massDensity, const BremsstrahlungGrid& grid, double deltaCutEv,
                                                    double bremCutEv, double lowEnergyEv);

double interpolateLogLog(const std::vector<double>& x, const std::vector<double>& y, double xv);
double rangeAt(const ElectronTables& t, bool positron, double energy);
double energyAtRange(const ElectronTables& t, bool positron, double range);

ChargedStep electronStep(const ElectronTables& t, bool positron, double& energy, Vec3& r, Vec3& u, double maxLength, std::uint64_t* seed, std::vector<ChargedSecondary>& out);

double radiationLength(const std::vector<BremsstrahlungComponent>& components);

Vec3 rotateDirection(const Vec3& axis, double cosTheta, double phi);

}
