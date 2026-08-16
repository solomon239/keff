#pragma once

#include <memory>
#include <string>
#include <vector>

#include "transport/Functions.h"

namespace keff::transport {

class AngleEnergy {
public:
    virtual ~AngleEnergy() = default;
    virtual void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const = 0;
};

class AngleDistribution {
public:
    AngleDistribution() = default;
    explicit AngleDistribution(hid_t group);
    bool empty() const { return energy_.empty(); }
    double sample(double energy, std::uint64_t* seed) const;

private:
    std::vector<double> energy_;
    std::vector<Tabular> distribution_;
};

class EnergyDistribution {
public:
    virtual ~EnergyDistribution() = default;
    virtual double sample(double energyIn, std::uint64_t* seed) const = 0;
};

class DiscretePhoton : public EnergyDistribution {
public:
    explicit DiscretePhoton(hid_t group);
    double sample(double energyIn, std::uint64_t* seed) const override;

private:
    int primaryFlag_;
    double energy_;
    double awr_;
};

class LevelInelastic : public EnergyDistribution {
public:
    explicit LevelInelastic(hid_t group);
    double sample(double energyIn, std::uint64_t* seed) const override;

private:
    double threshold_;
    double massRatio_;
};

struct OutgoingTable {
    Interp interpolation = Interp::LinLin;
    int nDiscrete = 0;
    std::vector<double> energyOut;
    std::vector<double> p;
    std::vector<double> c;
    std::vector<double> r;
    std::vector<double> a;
    std::vector<Tabular> angle;
};

struct IncidentGrid {
    std::vector<double> energy;
    std::vector<int> breakpoints;
    std::vector<Interp> interpolation;
};

IncidentGrid readIncidentGrid(hid_t group);
std::vector<OutgoingTable> readOutgoingTables(hid_t group, const std::string& name, const IncidentGrid& grid, int components);
double sampleOutgoingEnergy(const std::vector<OutgoingTable>& tables, const IncidentGrid& grid, double energyIn, std::uint64_t* seed,
                            int* outTable, int* outIndex, double* outFrac);

class ContinuousTabular : public EnergyDistribution {
public:
    explicit ContinuousTabular(hid_t group);
    double sample(double energyIn, std::uint64_t* seed) const override;

private:
    IncidentGrid grid_;
    std::vector<OutgoingTable> tables_;
};

class MaxwellEnergy : public EnergyDistribution {
public:
    explicit MaxwellEnergy(hid_t group);
    double sample(double energyIn, std::uint64_t* seed) const override;

private:
    double u_;
    std::unique_ptr<Tabulated1D> theta_;
};

class Evaporation : public EnergyDistribution {
public:
    explicit Evaporation(hid_t group);
    double sample(double energyIn, std::uint64_t* seed) const override;

private:
    double u_;
    std::unique_ptr<Tabulated1D> theta_;
};

class WattEnergy : public EnergyDistribution {
public:
    explicit WattEnergy(hid_t group);
    double sample(double energyIn, std::uint64_t* seed) const override;

private:
    double u_;
    std::unique_ptr<Tabulated1D> a_;
    std::unique_ptr<Tabulated1D> b_;
};

class UncorrelatedAngleEnergy : public AngleEnergy {
public:
    explicit UncorrelatedAngleEnergy(hid_t group);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;
    const AngleDistribution& angle() const { return angle_; }

private:
    AngleDistribution angle_;
    std::unique_ptr<EnergyDistribution> energy_;
};

class CorrelatedAngleEnergy : public AngleEnergy {
public:
    explicit CorrelatedAngleEnergy(hid_t group);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;
    const IncidentGrid& grid() const { return grid_; }
    const std::vector<OutgoingTable>& tables() const { return tables_; }

private:
    IncidentGrid grid_;
    std::vector<OutgoingTable> tables_;
};

class KalbachMann : public AngleEnergy {
public:
    explicit KalbachMann(hid_t group);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    IncidentGrid grid_;
    std::vector<OutgoingTable> tables_;
};

class NBodyPhaseSpace : public AngleEnergy {
public:
    explicit NBodyPhaseSpace(hid_t group);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    int nBodies_;
    double massRatio_;
    double awr_;
    double q_;
};

enum class EmissionMode { Prompt, Delayed, Total };

struct ReactionProduct {
    bool neutron = false;
    bool photon = false;
    EmissionMode mode = EmissionMode::Prompt;
    double decayRate = 0.0;
    std::unique_ptr<Function1D> yield;
    std::vector<Tabulated1D> applicability;
    std::vector<std::unique_ptr<AngleEnergy>> distribution;

    const AngleEnergy& chooseDistribution(double energyIn, std::uint64_t* seed) const;
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const;
};

ReactionProduct readProduct(hid_t group);

double maxwellSpectrum(double temperature, std::uint64_t* seed);
double wattSpectrum(double a, double b, std::uint64_t* seed);

}
