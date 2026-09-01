#include "transport/VarianceReduction.h"

#include <limits>

namespace keff::transport {

VarianceReduction::VarianceReduction(const VarianceReductionSettings& settings, const Aabb& meshBox) : s_(settings), lo_(meshBox.lo), hi_(meshBox.hi) {
    n_[0] = std::clamp(s_.meshX, 1, 400);
    n_[1] = std::clamp(s_.meshY, 1, 400);
    n_[2] = std::clamp(s_.meshZ, 1, 400);
    for (int i = 0; i < 3; ++i) h_[i] = (hi_[i] - lo_[i]) / n_[i];
    ne_ = std::max(1, s_.energyGroups);
    edges_.assign(static_cast<std::size_t>(ne_) + 1, 0.0);
    const double eLow = std::max(s_.energyMinEv, 1.0e-5);
    const double eHigh = std::max(s_.energyMaxEv, eLow * 1.0000001);
    for (int g = 0; g <= ne_; ++g) edges_[static_cast<std::size_t>(g)] = eLow * std::pow(eHigh / eLow, static_cast<double>(g) / ne_);
    edges_[static_cast<std::size_t>(ne_)] = eHigh;
    const std::size_t bins = static_cast<std::size_t>(ne_) * static_cast<std::size_t>(voxels());
    lower_.assign(bins, -1.0);
    upper_.assign(bins, 1.0);
    batch_.assign(bins, 0.0);
    sum_.assign(bins, 0.0);
    sumSq_.assign(bins, 0.0);
    if (s_.lowerBounds.size() == static_cast<int>(bins)) {
        for (std::size_t i = 0; i < bins; ++i) {
            lower_[i] = s_.lowerBounds[static_cast<int>(i)];
            upper_[i] = s_.upperRatio * lower_[i];
        }
    }
}

int VarianceReduction::energyBin(double energy) const {
    if (energy < edges_.front() || energy > edges_.back()) return -1;
    const auto it = std::upper_bound(edges_.begin(), edges_.end(), energy);
    return std::clamp(static_cast<int>(it - edges_.begin()) - 1, 0, ne_ - 1);
}

bool VarianceReduction::voxelOf(const Vec3& r, int* index) const {
    int idx[3];
    for (int i = 0; i < 3; ++i) {
        if (r[i] < lo_[i] || r[i] > hi_[i]) return false;
        idx[i] = std::clamp(static_cast<int>(std::floor((r[i] - lo_[i]) / h_[i])), 0, n_[i] - 1);
    }
    *index = (idx[0] * n_[1] + idx[1]) * n_[2] + idx[2];
    return true;
}

bool VarianceReduction::lookup(const Vec3& r, double energy, WeightWindow* out) const {
    const int e = energyBin(energy);
    if (e < 0) return false;
    int v;
    if (!voxelOf(r, &v)) return false;
    const std::size_t bin = static_cast<std::size_t>(e) * static_cast<std::size_t>(voxels()) + static_cast<std::size_t>(v);
    out->lower = lower_[bin];
    out->upper = upper_[bin];
    out->survival = out->lower * s_.survivalRatio;
    out->maxLowerBoundRatio = s_.maxLowerBoundRatio;
    out->maxSplit = s_.maxSplit;
    return true;
}

void VarianceReduction::score(const Vec3& r, const Vec3& u, double d, double weight, double energy) {
    const int e = energyBin(energy);
    if (e < 0) return;
    double t0 = 0.0, t1 = d;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(u[i]) < 1e-300) {
            if (r[i] < lo_[i] || r[i] > hi_[i]) return;
        } else {
            double a = (lo_[i] - r[i]) / u[i], b = (hi_[i] - r[i]) / u[i];
            if (a > b) std::swap(a, b);
            t0 = std::max(t0, a);
            t1 = std::min(t1, b);
        }
    }
    if (t0 >= t1) return;
    const Vec3 p = r + u * t0;
    int idx[3], step[3];
    double tmax[3], tdelta[3];
    const double inf = std::numeric_limits<double>::infinity();
    for (int i = 0; i < 3; ++i) {
        idx[i] = std::clamp(static_cast<int>(std::floor((p[i] - lo_[i]) / h_[i])), 0, n_[i] - 1);
        if (u[i] > 0.0) {
            step[i] = 1;
            tmax[i] = t0 + (lo_[i] + (idx[i] + 1) * h_[i] - p[i]) / u[i];
            tdelta[i] = h_[i] / u[i];
        } else if (u[i] < 0.0) {
            step[i] = -1;
            tmax[i] = t0 + (lo_[i] + idx[i] * h_[i] - p[i]) / u[i];
            tdelta[i] = -h_[i] / u[i];
        } else {
            step[i] = 0;
            tmax[i] = inf;
            tdelta[i] = inf;
        }
    }
    double tcur = t0;
    const std::size_t base = static_cast<std::size_t>(e) * static_cast<std::size_t>(voxels());
    while (tcur < t1) {
        int axis = 0;
        if (tmax[1] < tmax[axis]) axis = 1;
        if (tmax[2] < tmax[axis]) axis = 2;
        const double tn = std::min(tmax[axis], t1);
        const double add = weight * (tn - tcur);
        double* target = &batch_[base + static_cast<std::size_t>((idx[0] * n_[1] + idx[1]) * n_[2] + idx[2])];
#pragma omp atomic
        *target += add;
        tcur = tn;
        idx[axis] += step[axis];
        tmax[axis] += tdelta[axis];
        if (idx[axis] < 0 || idx[axis] >= n_[axis]) break;
    }
}

int VarianceReduction::validWindows() const {
    int n = 0;
    for (double x : lower_)
        if (x > 0.0) ++n;
    return n;
}

void VarianceReduction::endBatch(int batch, double sourceParticles) {
    if (!generating()) return;
    for (std::size_t i = 0; i < batch_.size(); ++i) {
        const double v = batch_[i] / sourceParticles;
        sum_[i] += v;
        sumSq_[i] += v * v;
        batch_[i] = 0.0;
    }
    ++realizations_;
    if (batch % std::max(1, s_.updateInterval) != 0) return;
    const double n = realizations_;
    const std::size_t bins = lower_.size();
    const std::size_t nv = static_cast<std::size_t>(voxels());
    const double voxelVolume = h_[0] * h_[1] * h_[2];
    std::vector<double> mean(bins), relErr(bins);
    for (std::size_t i = 0; i < bins; ++i) {
        mean[i] = sum_[i] / n;
        if (sum_[i] > 0.0) {
            const double variance = n > 1.0 ? (sumSq_[i] / n - mean[i] * mean[i]) / (n - 1.0) : 0.0;
            relErr[i] = std::sqrt(std::max(0.0, variance)) / mean[i];
        } else {
            relErr[i] = std::numeric_limits<double>::infinity();
        }
        mean[i] /= voxelVolume;
    }
    for (int e = 0; e < ne_; ++e) {
        double groupMax = 0.0;
        for (std::size_t v = 0; v < nv; ++v) groupMax = std::max(groupMax, mean[static_cast<std::size_t>(e) * nv + v]);
        if (groupMax > 0.0) {
            const double norm = 1.0 / (2.0 * groupMax);
            for (std::size_t v = 0; v < nv; ++v) mean[static_cast<std::size_t>(e) * nv + v] *= norm;
        }
    }
    for (std::size_t i = 0; i < bins; ++i) {
        if (sum_[i] <= 0.0 || relErr[i] > s_.errorThreshold) {
            lower_[i] = -1.0;
            upper_[i] = 1.0;
        } else {
            lower_[i] = mean[i];
            upper_[i] = s_.upperRatio * mean[i];
        }
    }
    if (realizations_ >= std::max(1, s_.maxRealizations)) {
        std::fill(sum_.begin(), sum_.end(), 0.0);
        std::fill(sumSq_.begin(), sumSq_.end(), 0.0);
        realizations_ = 0;
    }
}

}
