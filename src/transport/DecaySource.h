#pragma once

#include <QString>
#include <cstdint>
#include <functional>
#include <vector>

#include "data/DecayData.h"
#include "model/Project.h"
#include "transport/NuclideData.h"

namespace keff::transport {

using FissionDataLookup = std::function<const Nuclide*(const QString&)>;

class EmissionTimeline {
public:
    static bool build(const SourceDef& def, double decayOrigin, double windowStart, double windowEnd, bool followDecay, const FissionDataLookup& fissionData, EmissionTimeline* out, QString* error);
    static std::vector<QString> fissionCandidates(const SourceDef& def, bool followDecay);

    double total() const { return total_; }
    bool usesFissionData() const;
    QString fissionNuclides() const;
    double sampleTime(double xi) const;
    double sampleEnergy(double time, std::uint64_t* seed) const;
    double rateAt(double time) const;
    const std::vector<QString>& members() const { return names_; }
    double memberRateAt(std::size_t member, double time) const;

private:
    std::size_t segmentOf(double time) const;

    std::vector<QString> names_;
    std::vector<const EmissionSpectrum*> spectra_;
    std::vector<const Nuclide*> fission_;
    std::vector<double> fissionRate_;
    std::vector<double> times_;
    std::vector<std::vector<double>> rates_;
    std::vector<double> sums_;
    std::vector<double> cumulative_;
    double total_ = 0.0;
};

QString emissionParticleKey(ParticleType type);
QString emissionProblem(const SourceDef& def);

}
