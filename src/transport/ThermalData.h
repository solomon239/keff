#pragma once

#include <memory>
#include <string>
#include <vector>

#include "transport/Distributions.h"
#include "transport/Temperature.h"

namespace keff::transport {

class CoherentElasticAE : public AngleEnergy {
public:
    explicit CoherentElasticAE(const CoherentElasticXs* xs);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    const CoherentElasticXs* xs_;
};

class IncoherentElasticAE : public AngleEnergy {
public:
    explicit IncoherentElasticAE(hid_t group);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    double debyeWaller_ = 0.0;
};

class IncoherentElasticAEDiscrete : public AngleEnergy {
public:
    IncoherentElasticAEDiscrete(hid_t group, std::vector<double> energy);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    std::vector<double> energy_;
    std::vector<double> muOut_;
    std::size_t nMu_ = 0;
};

class IncoherentInelasticAEDiscrete : public AngleEnergy {
public:
    IncoherentInelasticAEDiscrete(hid_t group, std::vector<double> energy);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    std::vector<double> energy_;
    std::vector<double> energyOut_;
    std::vector<double> muOut_;
    std::size_t nOut_ = 0;
    std::size_t nMu_ = 0;
    bool skewed_ = false;
};

class IncoherentInelasticAE : public AngleEnergy {
public:
    explicit IncoherentInelasticAE(hid_t group);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    struct EnergyTable {
        std::size_t nOut = 0;
        std::vector<double> energyOut;
        std::vector<double> pdf;
        std::vector<double> cdf;
        std::vector<std::vector<double>> mu;
    };

    std::vector<double> energy_;
    std::vector<EnergyTable> tables_;
};

class MixedElasticAE : public AngleEnergy {
public:
    MixedElasticAE(hid_t group, const CoherentElasticXs* coherent, const Function1D* incoherent);
    void sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const override;

private:
    CoherentElasticAE coherentDist_;
    std::unique_ptr<AngleEnergy> incoherentDist_;
    const CoherentElasticXs* coherentXs_;
    const Function1D* incoherentXs_;
};

class ThermalData {
public:
    explicit ThermalData(hid_t group);
    void calculateXs(double energy, double& elastic, double& inelastic) const;
    void sample(double thermalElastic, double thermal, double energy, double& energyOut, double& mu, std::uint64_t* seed) const;

private:
    std::unique_ptr<Function1D> elasticXs_;
    std::unique_ptr<AngleEnergy> elasticDist_;
    std::unique_ptr<Function1D> inelasticXs_;
    std::unique_ptr<AngleEnergy> inelasticDist_;
};

class ThermalScattering {
public:
    static std::unique_ptr<ThermalScattering> load(const std::string& path, const std::string& name, double temperatureK);
    static std::unique_ptr<ThermalScattering> loadTemperatures(const std::string& path, const std::string& name, const std::vector<double>& requestedK, bool interpolate,
                                                               double toleranceK);
    static std::vector<int> availableTemperatures(const std::string& path, const std::string& name);

    std::string name;
    double awr = 0.0;
    double energyMax = 0.0;
    double kT = 0.0;
    double temperatureK = 0.0;
    std::vector<double> kTs;
    std::vector<std::string> nuclides;

    bool hasNuclide(const std::string& nuclide) const;
    void calculateXs(double energy, double& elastic, double& inelastic, int temp = 0) const { data_[static_cast<std::size_t>(temp)]->calculateXs(energy, elastic, inelastic); }
    void sample(double thermalElastic, double thermal, double energy, double& energyOut, double& mu, std::uint64_t* seed, int temp = 0) const {
        data_[static_cast<std::size_t>(temp)]->sample(thermalElastic, thermal, energy, energyOut, mu, seed);
    }
    int temperatureCount() const { return static_cast<int>(data_.size()); }
    int selectTemperature(double kT, bool interpolate, std::uint64_t* seed) const { return thermalTemperatureIndex(kTs, kT, interpolate, seed); }

private:
    static std::unique_ptr<ThermalScattering> loadSelected(const std::string& path, const std::string& name, const std::vector<int>& selected);
    std::vector<std::unique_ptr<ThermalData>> data_;
};

}
