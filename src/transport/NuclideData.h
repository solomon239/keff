#pragma once

#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "transport/Distributions.h"
#include "transport/Temperature.h"
#include "transport/ThermalData.h"

namespace keff::transport {

constexpr double kBoltzmannEv = 8.617333262e-5;
constexpr double kCacheInvalid = -1.0;

bool isFissionMt(int mt);
bool isDisappearanceMt(int mt);
bool isInelasticScatterMt(int mt);

struct ReactionData {
    int mt = 0;
    double q = 0.0;
    bool centerOfMass = false;
    bool redundant = false;
    int threshold = 0;
    std::vector<double> xs;
    std::vector<std::vector<double>> xsMore;
    std::vector<int> thresholdMore;
    std::vector<ReactionProduct> products;

    double xsAt(int gridIndex, double fraction, int temp = 0) const;
};

struct UrrData {
    Interp interpolation = Interp::LinLin;
    int inelasticFlag = -1;
    int absorptionFlag = -1;
    bool multiplySmooth = false;
    std::vector<double> energy;
    int nCdf = 0;
    std::vector<double> cdf;
    std::vector<double> elastic;
    std::vector<double> fission;
    std::vector<double> capture;

    bool inBounds(double e) const { return !energy.empty() && energy.front() < e && e < energy.back(); }
};

struct MicroXs {
    double total = 0.0;
    double absorption = 0.0;
    double fission = 0.0;
    double nuFission = 0.0;
    double elastic = kCacheInvalid;
    double lastEnergy = 0.0;
    int indexGrid = 0;
    int indexTemp = 0;
    int sabTemp = 0;
    double lastKt = -1.0;
    double photonProd = 0.0;
    double interpFactor = 0.0;
    bool useUrr = false;
    double thermal = 0.0;
    double thermalElastic = 0.0;
    bool useSab = false;
    const ThermalScattering* lastSab = nullptr;
    double lastSabFraction = 0.0;
};

class Nuclide {
public:
    static std::unique_ptr<Nuclide> load(const std::string& path, const std::string& expectedName, double temperatureK);
    static std::unique_ptr<Nuclide> loadTemperatures(const std::string& path, const std::string& expectedName, const std::vector<double>& requestedK, bool interpolate,
                                                     double toleranceK, bool* revertedToNearest = nullptr);
    static std::vector<int> availableTemperatures(const std::string& path, const std::string& expectedName);

    std::string name;
    int atomicNumber = 0;
    int massNumber = 0;
    int metastable = 0;
    double awr = 0.0;
    double kT = 0.0;
    std::vector<double> kTs;
    std::vector<double> energy0K;
    std::vector<double> elastic0K;
    bool resonant = false;
    double elasticXs0K(double energy) const;
    bool fissionable = false;
    bool hasPartialFission = false;
    int nPrecursor = 0;

    double nu(double energy, EmissionMode mode, int group = 0) const;
    void calculateXs(double energy, std::uint64_t urrSeed, int index, MicroXs& micro) const;
    void calculateXs(double energy, std::uint64_t urrSeed, int index, const ThermalScattering* sab, double sabFraction, MicroXs& micro,
                     const TempSelect* select = nullptr) const;
    void buildPhotonProduction();
    bool hasPhotonProduction() const { return !temps_[0].photonProd.empty(); }
    void samplePhotonProduct(const MicroXs& micro, double energy, std::uint64_t* seed, int* reactionIndex, int* productIndex) const;
    int temperatureCount() const { return static_cast<int>(temps_.size()); }
    double elasticXs(const MicroXs& micro) const;
    const ReactionData* reaction(int mt) const;
    double energyMin() const { return temps_[0].energy.front(); }
    double energyMax() const { return temps_[0].energy.back(); }

    std::vector<ReactionData> reactions;
    std::vector<int> fissionReactions;
    std::vector<int> inelasticReactions;

private:
    void buildDerived();
    void buildLogGrid();
    void calculateSabXs(double energy, const ThermalScattering& sab, double sabFraction, MicroXs& micro, const TempSelect* select) const;
    void calculateUrr(double energy, std::uint64_t urrSeed, int index, MicroXs& micro) const;
    static std::unique_ptr<Nuclide> loadSelected(const std::string& path, const std::string& expectedName, const std::vector<int>& selected);

    struct TempData {
        std::vector<double> energy;
        std::vector<int> logIndex;
        std::vector<double> total;
        std::vector<double> absorption;
        std::vector<double> fission;
        std::vector<double> nuFission;
        std::vector<double> photonProd;
        bool urrPresent = false;
        UrrData urr;
    };

    std::vector<TempData> temps_;
    std::unordered_map<int, int> reactionIndex_;
    std::unique_ptr<Function1D> totalNu_;
    int urrInelasticReaction_ = -1;
};

constexpr double kEnergyMin = 1.0e-5;
constexpr double kEnergyMax = 2.0e7;
constexpr int kLogBins = 8000;

double logSpacing();
int logUnionIndex(double energy);

}
