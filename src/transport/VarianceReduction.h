#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "core/Math.h"
#include "model/AdvancedTransport.h"
#include "transport/Rng.h"

namespace keff::transport {

constexpr double kWeightWindowRelTol = 1.0e-9;

struct WeightWindow {
    double lower = -1.0;
    double upper = 1.0;
    double maxLowerBoundRatio = 1.0;
    double survival = 0.5;
    double cutoff = 1.0e-38;
    int maxSplit = 10;

    bool valid() const { return lower > 0.0; }
    void scale(double factor) {
        lower *= factor;
        upper *= factor;
        survival *= factor;
    }
};

class VarianceReduction {
public:
    VarianceReduction(const VarianceReductionSettings& settings, const Aabb& meshBox);

    const VarianceReductionSettings& settings() const { return s_; }
    bool survival() const { return s_.survivalBiasing; }
    bool windows() const { return s_.weightWindows; }
    bool generating() const { return s_.weightWindows && s_.lowerBounds.isEmpty(); }
    bool lookup(const Vec3& r, double energy, WeightWindow* out) const;
    void score(const Vec3& r, const Vec3& u, double d, double weight, double energy);
    void endBatch(int batch, double sourceParticles);
    int validWindows() const;
    const std::vector<double>& lower() const { return lower_; }
    int voxels() const { return n_[0] * n_[1] * n_[2]; }
    int groups() const { return ne_; }

    static void roulette(double* weight, double surviveWeight, std::uint64_t* seed) {
        if (surviveWeight * prn(seed) < *weight)
            *weight = surviveWeight;
        else
            *weight = 0.0;
    }

private:
    int energyBin(double energy) const;
    bool voxelOf(const Vec3& r, int* index) const;

    VarianceReductionSettings s_;
    Vec3 lo_;
    Vec3 hi_;
    int n_[3] = {1, 1, 1};
    double h_[3] = {1, 1, 1};
    int ne_ = 1;
    std::vector<double> edges_;
    std::vector<double> lower_;
    std::vector<double> upper_;
    std::vector<double> batch_;
    std::vector<double> sum_;
    std::vector<double> sumSq_;
    int realizations_ = 0;
};

inline double biasSourceDirection(const VarianceReductionSettings& v, Vec3* u, std::uint64_t* seed) {
    const Vec3 axis = Vec3{v.biasX, v.biasY, v.biasZ}.normalized();
    const double cosMax = std::cos(radians(v.biasHalfAngle));
    if (prn(seed) < v.biasFraction) {
        const double mu = 1.0 - prn(seed) * (1.0 - cosMax);
        const double phi = 2.0 * kPi * prn(seed);
        const Vec3 helper = std::abs(axis.x) < 0.9 ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        const Vec3 e1 = axis.cross(helper).normalized();
        const Vec3 e2 = axis.cross(e1);
        const double s = std::sqrt(std::max(0.0, 1.0 - mu * mu));
        *u = (axis * mu + e1 * (s * std::cos(phi)) + e2 * (s * std::sin(phi))).normalized();
    } else {
        const double mu = 2.0 * prn(seed) - 1.0;
        const double phi = 2.0 * kPi * prn(seed);
        const double s = std::sqrt(std::max(0.0, 1.0 - mu * mu));
        *u = {s * std::cos(phi), s * std::sin(phi), mu};
    }
    double q = (1.0 - v.biasFraction) / (4.0 * kPi);
    if (u->dot(axis) >= cosMax) q += v.biasFraction / (2.0 * kPi * (1.0 - cosMax));
    return (1.0 / (4.0 * kPi)) / q;
}

struct WeightWindowAction {
    int copies = 1;
    double weight = 0.0;
};

template <class P>
WeightWindowAction applyWeightWindow(const VarianceReduction& vr, P& p, WeightWindow ww, std::uint64_t* seed, int maxHistorySplits) {
    WeightWindowAction a;
    a.weight = p.weight;
    if (!ww.valid() || p.energy <= 0.0 || !p.alive) return a;
    if (p.wgtWwBorn == -1.0) p.wgtWwBorn = (ww.lower + ww.upper) / 2.0;
    ww.scale(p.wgtBorn / p.wgtWwBorn);
    const double weight = p.weight;
    if (weight < ww.cutoff) {
        a.weight = 0.0;
        return a;
    }
    if (p.wwFactor == 0.0 && ww.maxLowerBoundRatio > 1.0 && weight > ww.lower * ww.maxLowerBoundRatio) p.wwFactor = weight / (ww.lower * ww.maxLowerBoundRatio);
    if (p.wwFactor > 1.0) ww.scale(p.wwFactor);
    if (weight > ww.upper * (1.0 + kWeightWindowRelTol)) {
        if (p.nSplit >= maxHistorySplits) return a;
        double nSplit = std::max(2.0, std::ceil(weight / ((1.0 + kWeightWindowRelTol) * ww.upper)));
        nSplit = std::min(nSplit, static_cast<double>(ww.maxSplit));
        p.nSplit += static_cast<int>(nSplit);
        a.copies = static_cast<int>(std::round(nSplit));
        a.weight = weight / nSplit;
    } else if (weight < ww.lower * (1.0 - kWeightWindowRelTol)) {
        double w = weight;
        const double survive = std::min(weight * ww.maxSplit, ww.survival);
        VarianceReduction::roulette(&w, survive, seed);
        a.weight = w;
    }
    (void)vr;
    return a;
}

}
