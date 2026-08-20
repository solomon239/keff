#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "transport/PhotonData.h"

namespace keff::transport {

struct BremsstrahlungData {
    std::vector<double> pdf;
    std::vector<double> cdf;
    std::vector<double> yield;
};

struct MaterialBremsstrahlung {
    BremsstrahlungData electron;
    BremsstrahlungData positron;
};

struct BremsstrahlungComponent {
    const PhotonInteraction* element = nullptr;
    double atomDensity = 0.0;
};

void spline(int n, const double x[], const double y[], double z[]);
double splineIntegrate(int n, const double x[], const double y[], const double z[], double xa, double xb);

std::unique_ptr<MaterialBremsstrahlung> buildMaterialBremsstrahlung(const std::vector<BremsstrahlungComponent>& components, double massDensity, const BremsstrahlungGrid& grid);

void materialStoppingPowers(const std::vector<BremsstrahlungComponent>& components, double massDensity, const BremsstrahlungGrid& grid, bool positron, std::vector<double>& collision,
                            std::vector<double>& radiative, std::vector<double>& dcsWeighted);

void thickTargetBremsstrahlung(const MaterialBremsstrahlung& data, const BremsstrahlungGrid& grid, bool positron, double energy, double photonCutoff, std::uint64_t* seed,
                               std::vector<double>& emitted);

}
