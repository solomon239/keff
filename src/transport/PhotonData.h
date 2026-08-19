#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "transport/Functions.h"

namespace keff::transport {

constexpr double kMassElectronEv = 0.51099895000e6;
constexpr double kInverseFineStructure = 137.035999084;
constexpr double kPlanckCEvAngstrom = 1.2398419839593942e4;

namespace photon_detail {

double comptonProfileTailIntegral(double pz, double pzLast, double profileLast, double slope);
double invertComptonProfileTail(double integral, double pzLast, double profileLast, double slope);
double comptonEnergyRatio(double alpha, double mu, double pz);

}

std::pair<double, double> kleinNishina(double alpha, std::uint64_t* seed);

struct BremsstrahlungGrid {
    std::vector<double> energy;
    std::vector<double> photonEnergy;
};

struct PhotonXs {
    double coherent = 0.0;
    double incoherent = 0.0;
    double photoelectric = 0.0;
    double pairProduction = 0.0;
    double total = 0.0;
    double lastEnergy = -1.0;
    int indexGrid = 0;
    double interpFactor = 0.0;
};

struct RelaxationEvent {
    bool auger = false;
    double energy = 0.0;
};

class PhotonInteraction {
public:
    static std::unique_ptr<PhotonInteraction> load(const std::string& path, const std::string& name, BremsstrahlungGrid* grid = nullptr, double photonCutoff = 1000.0);

    std::string name;
    int Z = 0;

    void calculateXs(double energy, PhotonXs& xs) const;
    void comptonScatter(double alpha, bool doppler, double& alphaOut, double& mu, int& shell, std::uint64_t* seed) const;
    double rayleighScatter(double alpha, std::uint64_t* seed) const;
    void pairProduction(double alpha, double& eElectron, double& ePositron, double& muElectron, double& muPositron, std::uint64_t* seed) const;
    int samplePhotoelectricShell(const PhotonXs& xs, double target) const;
    void atomicRelaxation(int shell, double photonEnergy, double energyCutoff, std::uint64_t* seed, std::vector<RelaxationEvent>& events) const;

    int shellCount() const { return static_cast<int>(shells_.size()); }
    double shellBindingEnergy(int shell) const { return shells_[static_cast<std::size_t>(shell)].bindingEnergy; }
    bool hasAtomicRelaxation() const { return hasAtomicRelaxation_; }
    int subshellForComptonShell(int comptonShell) const { return subshellMap_.empty() ? -1 : subshellMap_[static_cast<std::size_t>(comptonShell)]; }
    double comptonBindingEnergy(int comptonShell) const { return bindingEnergy_[static_cast<std::size_t>(comptonShell)]; }
    const std::vector<double>& energyGrid() const { return energy_; }
    const std::vector<double>& photoelectricShellLogXs(int shell) const { return shellXs_[static_cast<std::size_t>(shell)]; }
    bool hasBremsstrahlung() const { return !dcs_.empty(); }
    std::size_t dcsRows() const { return dcsRows_; }
    std::size_t dcsCols() const { return dcsCols_; }
    const std::vector<double>& dcs() const { return dcs_; }
    const std::vector<double>& stoppingPowerRadiative() const { return stoppingPowerRadiative_; }
    const std::vector<double>& electronsPerShell() const { return nElectrons_; }
    const std::vector<double>& ionizationEnergy() const { return ionizationEnergy_; }
    double meanExcitationEnergy() const { return meanExcitationEnergy_; }
    int shellThreshold(int shell) const { return shells_[static_cast<std::size_t>(shell)].threshold; }

private:
    struct Transition {
        int primary = -1;
        int secondary = -1;
        double energy = 0.0;
        double probability = 0.0;
    };
    struct Shell {
        int indexSubshell = -1;
        int threshold = 0;
        double bindingEnergy = 0.0;
        std::vector<Transition> transitions;
    };
    struct ShellKinematics {
        double pzMax = 0.0;
        double cLimit = 0.0;
        double profileMass = 0.0;
    };

    double comptonProfileCdf(int shell, double pz) const;
    double invertComptonProfileCdf(int shell, double c) const;
    ShellKinematics comptonShellKinematics(double alpha, double mu, double energy, int shell) const;
    bool sampleComptonMomentum(double alpha, double mu, double energy, int shell, const ShellKinematics& k, double& energyOut, std::uint64_t* seed) const;
    bool comptonDopplerConditional(double alpha, double mu, double energy, double& energyOut, int& shell, std::uint64_t* seed) const;
    void comptonDoppler(double alpha, double mu, double& energyOut, int& shell, std::uint64_t* seed) const;

    std::vector<double> energy_;
    std::vector<double> coherent_;
    std::vector<double> incoherent_;
    std::vector<double> photoelectricTotal_;
    std::vector<double> pairProductionTotal_;
    std::vector<std::vector<double>> shellXs_;
    std::vector<Shell> shells_;
    bool hasAtomicRelaxation_ = false;

    std::unique_ptr<Tabulated1D> coherentIntFormFactor_;
    std::unique_ptr<Tabulated1D> incoherentFormFactor_;

    std::vector<double> electronPdf_;
    std::vector<double> bindingEnergy_;
    std::vector<int> subshellMap_;
    std::vector<double> profilePz_;
    std::vector<std::vector<double>> profilePdf_;
    std::vector<std::vector<double>> profileCdf_;
    std::vector<double> profileTailSlope_;
    std::vector<double> profileNegativeMass_;

    std::vector<double> dcs_;
    std::size_t dcsRows_ = 0;
    std::size_t dcsCols_ = 0;
    std::vector<double> stoppingPowerRadiative_;
    std::vector<double> nElectrons_;
    std::vector<double> ionizationEnergy_;
    double meanExcitationEnergy_ = 0.0;
};

}
