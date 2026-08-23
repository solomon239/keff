#include "transport/DecaySource.h"

#include <algorithm>
#include <cmath>

#include "transport/Rng.h"

namespace keff::transport {

QString emissionParticleKey(ParticleType type) {
    switch (type) {
    case ParticleType::Neutron: return QStringLiteral("neutron");
    case ParticleType::Photon: return QStringLiteral("photon");
    case ParticleType::Alpha: return QStringLiteral("alpha");
    case ParticleType::Electron: return QStringLiteral("electron");
    case ParticleType::Proton: return QStringLiteral("proton");
    default: return QStringLiteral("fragment");
    }
}

bool EmissionTimeline::build(const SourceDef& def, double decayOrigin, double windowStart, double windowEnd, bool followDecay, const FissionDataLookup& fissionData, EmissionTimeline* out, QString* error) {
    const DecayLibrary& library = DecayLibrary::instance();
    const DecayNuclide* parent = library.find(def.emissionNuclide);
    if (!parent) {
        if (error) *error = QStringLiteral("%1 is not in the decay data.").arg(def.emissionNuclide);
        return false;
    }
    if (parent->stable()) {
        if (error) *error = QStringLiteral("%1 is stable and does not emit.").arg(def.emissionNuclide);
        return false;
    }
    const QString key = emissionParticleKey(def.particle);
    DecayChain chain;
    if (followDecay) {
        chain = DecayChain::build(library, def.emissionNuclide);
    } else {
        chain.names = {def.emissionNuclide};
        chain.nuclide = {parent};
        chain.lambda = {parent->lambda()};
        chain.feeds.assign(1, {});
    }
    const std::size_t n = chain.names.size();
    EmissionTimeline t;
    t.names_ = chain.names;
    t.spectra_.assign(n, nullptr);
    bool any = false;
    for (std::size_t i = 0; i < n; ++i) {
        if (chain.nuclide[i]) t.spectra_[i] = chain.nuclide[i]->spectrum(key);
        any |= t.spectra_[i] != nullptr;
    }
    t.fission_.assign(n, nullptr);
    t.fissionRate_.assign(n, 0.0);
    if (key == QLatin1String("neutron") && fissionData) {
        for (std::size_t i = 0; i < n; ++i) {
            if (t.spectra_[i] || !chain.nuclide[i] || chain.lambda[i] <= 0.0) continue;
            double branching = 0.0;
            for (const DecayMode& m : chain.nuclide[i]->modes)
                if (m.type == QLatin1String("sf")) branching += m.branching;
            if (branching <= 0.0) continue;
            const Nuclide* data = fissionData(chain.names[i]);
            if (!data || !data->fissionable || data->fissionReactions.empty()) continue;
            const double nu = data->nu(std::max(0.0253, data->energyMin() * 1.0000001), EmissionMode::Total);
            if (nu <= 0.0) continue;
            t.fission_[i] = data;
            t.fissionRate_[i] = chain.lambda[i] * branching * nu;
            any = true;
        }
    }
    if (!any) {
        if (error) *error = QStringLiteral("%1 and its decay products have no %2 emission in the decay data.").arg(def.emissionNuclide, key);
        return false;
    }
    std::vector<double> atoms(n, 0.0);
    atoms[0] = def.intensity / chain.lambda[0];
    const bool varying = followDecay || windowEnd > windowStart;
    const int points = varying && windowEnd > windowStart ? 257 : 2;
    t.times_.resize(static_cast<std::size_t>(points));
    for (int k = 0; k < points; ++k) {
        const double f = points > 2 ? static_cast<double>(k) / (points - 1) : static_cast<double>(k);
        const double shaped = points > 2 ? f * f : f;
        t.times_[static_cast<std::size_t>(k)] = windowStart + (windowEnd - windowStart) * shaped;
    }
    t.rates_.assign(t.times_.size(), std::vector<double>(n, 0.0));
    t.sums_.assign(t.times_.size(), 0.0);
    for (std::size_t k = 0; k < t.times_.size(); ++k) {
        const std::vector<double> now = followDecay ? chain.evolve(atoms, t.times_[k] - decayOrigin) : atoms;
        for (std::size_t i = 0; i < n; ++i) {
            const double r = t.spectra_[i] ? now[i] * t.spectra_[i]->yield() : now[i] * t.fissionRate_[i];
            t.rates_[k][i] = r;
            t.sums_[k] += r;
        }
    }
    t.cumulative_.assign(t.times_.size(), 0.0);
    for (std::size_t k = 1; k < t.times_.size(); ++k)
        t.cumulative_[k] = t.cumulative_[k - 1] + 0.5 * (t.sums_[k] + t.sums_[k - 1]) * (t.times_[k] - t.times_[k - 1]);
    t.total_ = windowEnd > windowStart ? t.cumulative_.back() : t.sums_.front();
    *out = std::move(t);
    return true;
}

bool EmissionTimeline::usesFissionData() const {
    for (const Nuclide* n : fission_)
        if (n) return true;
    return false;
}

QString EmissionTimeline::fissionNuclides() const {
    QStringList out;
    for (std::size_t i = 0; i < fission_.size(); ++i)
        if (fission_[i]) out << names_[i];
    return out.join(QStringLiteral(", "));
}

std::size_t EmissionTimeline::segmentOf(double time) const {
    if (times_.size() < 2) return 0;
    const auto it = std::upper_bound(times_.begin(), times_.end(), time);
    std::size_t k = it == times_.begin() ? 0 : static_cast<std::size_t>(it - times_.begin()) - 1;
    return std::min(k, times_.size() - 2);
}

double EmissionTimeline::rateAt(double time) const {
    if (times_.size() < 2) return sums_.front();
    const std::size_t k = segmentOf(time);
    const double h = times_[k + 1] - times_[k];
    const double f = h > 0.0 ? std::clamp((time - times_[k]) / h, 0.0, 1.0) : 0.0;
    return sums_[k] * (1.0 - f) + sums_[k + 1] * f;
}

double EmissionTimeline::memberRateAt(std::size_t member, double time) const {
    if (times_.size() < 2) return rates_.front()[member];
    const std::size_t k = segmentOf(time);
    const double h = times_[k + 1] - times_[k];
    const double f = h > 0.0 ? std::clamp((time - times_[k]) / h, 0.0, 1.0) : 0.0;
    return rates_[k][member] * (1.0 - f) + rates_[k + 1][member] * f;
}

double EmissionTimeline::sampleTime(double xi) const {
    if (times_.size() < 2 || cumulative_.back() <= 0.0) return times_.front();
    const double target = xi * cumulative_.back();
    const std::size_t k = static_cast<std::size_t>(std::min<std::ptrdiff_t>(
        std::upper_bound(cumulative_.begin(), cumulative_.end(), target) - cumulative_.begin() - 1, static_cast<std::ptrdiff_t>(times_.size()) - 2));
    const double h = times_[k + 1] - times_[k];
    const double r0 = sums_[k], r1 = sums_[k + 1];
    const double want = target - cumulative_[k];
    const double slope = (r1 - r0) / h;
    double dt;
    if (std::abs(slope) < 1e-14 * std::max(r0, r1)) {
        dt = r0 > 0.0 ? want / r0 : 0.0;
    } else {
        const double disc = std::max(0.0, r0 * r0 + 2.0 * slope * want);
        dt = (-r0 + std::sqrt(disc)) / slope;
    }
    return times_[k] + std::clamp(dt, 0.0, h);
}

double EmissionTimeline::sampleEnergy(double time, std::uint64_t* seed) const {
    const std::size_t n = names_.size();
    const double total = rateAt(time);
    double pick = prn(seed) * total, sum = 0.0;
    std::size_t chosen = n;
    for (std::size_t i = 0; i < n; ++i) {
        if (!spectra_[i] && !fission_[i]) continue;
        sum += memberRateAt(i, time);
        chosen = i;
        if (pick <= sum) break;
    }
    if (fission_[chosen]) {
        const ReactionData& rx = fission_[chosen]->reactions[static_cast<std::size_t>(fission_[chosen]->fissionReactions[0])];
        for (int attempt = 0; attempt < 1000; ++attempt) {
            double e, mu;
            rx.products[0].sample(0.0253, e, mu, seed);
            if (e < kEnergyMax) return e;
        }
        return 2.0e6;
    }
    const double a = prn(seed), b = prn(seed);
    return spectra_[chosen]->sample(a, b);
}

std::vector<QString> EmissionTimeline::fissionCandidates(const SourceDef& def, bool followDecay) {
    std::vector<QString> out;
    if (def.particle != ParticleType::Neutron) return out;
    const DecayLibrary& library = DecayLibrary::instance();
    if (!library.find(def.emissionNuclide)) return out;
    const DecayChain chain = DecayChain::build(library, def.emissionNuclide);
    for (std::size_t i = 0; i < chain.names.size(); ++i) {
        if (i > 0 && !followDecay) break;
        const DecayNuclide* nuc = chain.nuclide[i];
        if (!nuc || nuc->spectrum(QStringLiteral("neutron"))) continue;
        for (const DecayMode& m : nuc->modes)
            if (m.type == QLatin1String("sf") && m.branching > 0.0) {
                out.push_back(nuc->name);
                break;
            }
    }
    return out;
}

QString emissionProblem(const SourceDef& def) {
    QString error;
    if (!DecayLibrary::instance().loadDefault(&error)) return error;
    const DecayNuclide* nuc = DecayLibrary::instance().find(def.emissionNuclide);
    if (!nuc) return QStringLiteral("%1 is not in the decay data.").arg(def.emissionNuclide);
    if (nuc->stable()) return QStringLiteral("%1 is stable and does not emit.").arg(def.emissionNuclide);
    return {};
}

}
