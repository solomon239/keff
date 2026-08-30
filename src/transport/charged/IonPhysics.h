#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "core/Math.h"
#include "transport/charged/ElectronPhysics.h"

namespace keff::transport::charged {

constexpr double kProtonMassEv = 938.272088e6;
constexpr double kAlphaMassEv = 3727.379378e6;
constexpr double kAtomicMassEv = 931.49410242e6;

struct IonScatterTarget {
    int z = 0;
    double massEv = 0.0;
    double density = 0.0;
};

struct IonTables {
    std::vector<double> energy;
    std::vector<double> sProton;
    std::vector<double> energyAlpha;
    std::vector<double> sAlpha;
    std::vector<double> csdaProton;
    std::vector<double> csdaAlpha;
    double electronDensity = 0.0;
    double zEffective = 0.0;
    double fermiEnergy = 0.0;
    double radiationLength = 0.0;
    double massDensity = 0.0;
    std::vector<IonScatterTarget> targets;
    bool singleScattering = false;
};

std::unique_ptr<IonTables> buildIonTables(const std::vector<BremsstrahlungComponent>& components, const std::vector<double>& massNumbers, double massDensity, int excludeZ = 0);

double ionEffectiveCharge(const IonTables& t, int z, double massEv, double kinetic, double* chargeCorrection);
double ionStoppingPower(const IonTables& t, int z, double massEv, double kinetic);
double ionMass(int z, int a);

double ionScreening(int zProjectile, int zTarget, double mom2, double invBeta2);
double ionCoulombFactor(int zProjectile, int zTarget, double mom2, double invBeta2);
double ionHardCrossSection(double factor, double screening, double xCut);
double ionSoftMoment(double factor, double screening, double xCut);
double ionSampleOneMinusCos(double screening, double xCut, double xi);

ChargedStep ionStep(const IonTables& t, int z, double massEv, double& kinetic, Vec3& r, Vec3& u, double maxLength, std::uint64_t* seed);

}
