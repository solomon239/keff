#include "transport/NuclideData.h"
#include "transport/Rng.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace keff::transport {

bool isFissionMt(int mt) { return mt == 18 || mt == 19 || mt == 20 || mt == 21 || mt == 38; }

bool isDisappearanceMt(int mt) {
    if (mt >= 101 && mt <= 117) return true;
    if (mt >= 600 && mt <= 849) return true;
    return mt == 155 || mt == 182 || mt == 191 || mt == 192 || mt == 193 || mt == 197;
}

bool isInelasticScatterMt(int mt) {
    if (mt < 100) {
        if (isFissionMt(mt)) return false;
        return mt >= 5 && mt != 27;
    }
    if (mt <= 200) return !isDisappearanceMt(mt);
    return mt >= 875 && mt <= 891;
}

double logSpacing() {
    static const double spacing = std::log(kEnergyMax / kEnergyMin) / kLogBins;
    return spacing;
}

int logUnionIndex(double energy) {
    thread_local double lastEnergy = -1.0;
    thread_local int lastIndex = 0;
    if (energy != lastEnergy) {
        const double clamped = std::clamp(energy, kEnergyMin, kEnergyMax * (1.0 - 1e-12));
        lastIndex = static_cast<int>(std::log(clamped / kEnergyMin) / logSpacing());
        lastEnergy = energy;
    }
    return lastIndex;
}

double ReactionData::xsAt(int gridIndex, double fraction, int temp) const {
    const int th = temp == 0 ? threshold : thresholdMore[static_cast<std::size_t>(temp - 1)];
    if (gridIndex < th) return 0.0;
    const std::vector<double>& v = temp == 0 ? xs : xsMore[static_cast<std::size_t>(temp - 1)];
    const std::size_t i = static_cast<std::size_t>(gridIndex - th);
    return (1.0 - fraction) * v[i] + fraction * v[i + 1];
}

std::vector<int> Nuclide::availableTemperatures(const std::string& path, const std::string& expectedName) {
    h5::Handle file = h5::openFile(path);
    h5::Handle group = h5::openGroup(file, expectedName);
    h5::Handle kts = h5::openGroup(group, "kTs");
    std::vector<int> available;
    for (const std::string& name : h5::childNames(kts)) available.push_back(static_cast<int>(std::lround(h5::readScalar(kts, name) / kBoltzmannEv)));
    std::sort(available.begin(), available.end());
    return available;
}

std::unique_ptr<Nuclide> Nuclide::load(const std::string& path, const std::string& expectedName, double temperatureK) {
    h5::Handle file = h5::openFile(path);
    h5::Handle group = h5::openGroup(file, expectedName);
    h5::Handle kts = h5::openGroup(group, "kTs");
    const double target = temperatureK * kBoltzmannEv;
    int chosen = 0;
    double bestDiff = std::numeric_limits<double>::infinity();
    for (const std::string& name : h5::childNames(kts)) {
        const double kt = h5::readScalar(kts, name);
        const double diff = std::abs(kt - target);
        if (diff < bestDiff) {
            bestDiff = diff;
            chosen = static_cast<int>(std::lround(kt / kBoltzmannEv));
        }
    }
    return loadSelected(path, expectedName, {chosen});
}

std::unique_ptr<Nuclide> Nuclide::loadTemperatures(const std::string& path, const std::string& expectedName, const std::vector<double>& requestedK, bool interpolate,
                                                   double toleranceK, bool* revertedToNearest) {
    const std::vector<int> available = availableTemperatures(path, expectedName);
    if (interpolate && available.size() == 1) {
        interpolate = false;
        if (revertedToNearest) *revertedToNearest = true;
    }
    return loadSelected(path, expectedName, temperaturesToRead(available, requestedK, interpolate, toleranceK, expectedName));
}

std::unique_ptr<Nuclide> Nuclide::loadSelected(const std::string& path, const std::string& expectedName, const std::vector<int>& selected) {
    h5::Handle file = h5::openFile(path);
    h5::Handle group = h5::openGroup(file, expectedName);
    auto nuc = std::make_unique<Nuclide>();
    nuc->name = expectedName;
    nuc->atomicNumber = h5::attrInt(group, "Z");
    nuc->massNumber = h5::attrInt(group, "A");
    nuc->metastable = h5::attrInt(group, "metastable");
    nuc->awr = h5::attrDouble(group, "atomic_weight_ratio");

    h5::Handle kts = h5::openGroup(group, "kTs");
    std::vector<std::string> chosen;
    for (int t : selected) {
        const std::string key = std::to_string(t) + "K";
        chosen.push_back(key);
        nuc->kTs.push_back(h5::readScalar(kts, key));
    }
    nuc->kT = nuc->kTs.front();
    nuc->temps_.resize(chosen.size());

    {
        h5::Handle eg = h5::openGroup(group, "energy");
        for (std::size_t t = 0; t < chosen.size(); ++t) nuc->temps_[t].energy = h5::readVector(eg, chosen[t]);
    }

    {
        h5::Handle eg = h5::openGroup(group, "energy");
        const std::vector<std::string> keys = h5::childNames(eg);
        if (std::find(keys.begin(), keys.end(), "0K") != keys.end()) {
            nuc->energy0K = h5::readVector(eg, "0K");
            h5::Handle r2 = h5::openGroup(group, "reactions/reaction_002");
            if (h5::exists(r2, "0K")) {
                h5::Handle tg = h5::openGroup(r2, "0K");
                nuc->elastic0K = h5::readVector(tg, "xs");
            }
            if (nuc->elastic0K.size() != nuc->energy0K.size()) {
                nuc->energy0K.clear();
                nuc->elastic0K.clear();
            }
        }
    }

    h5::Handle rxs = h5::openGroup(group, "reactions");
    std::vector<std::string> names = h5::childNames(rxs);
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        if (name.rfind("reaction_", 0) != 0) continue;
        h5::Handle rg = h5::openGroup(rxs, name);
        ReactionData rx;
        rx.q = h5::hasAttribute(rg, "q_reaction") ? h5::attrDouble(rg, "q_reaction") : h5::attrDouble(rg, "Q_value");
        rx.mt = h5::attrInt(rg, "mt");
        rx.centerOfMass = h5::attrInt(rg, "center_of_mass") == 1;
        rx.redundant = h5::hasAttribute(rg, "redundant") && h5::attrInt(rg, "redundant") == 1;
        for (std::size_t t = 0; t < chosen.size(); ++t) {
            h5::Handle tg = h5::openGroup(rg, chosen[t]);
            h5::Handle ds = h5::openDataset(tg, "xs");
            const int threshold = h5::attrInt(ds, "threshold_idx");
            std::vector<double> values = h5::readDataset(ds).data;
            if (t == 0) {
                rx.threshold = threshold;
                rx.xs = std::move(values);
            } else {
                rx.thresholdMore.push_back(threshold);
                rx.xsMore.push_back(std::move(values));
            }
        }
        std::vector<std::pair<int, std::string>> productNames;
        for (const std::string& child : h5::childNames(rg))
            if (child.rfind("product_", 0) == 0) productNames.push_back({std::stoi(child.substr(8)), child});
        std::sort(productNames.begin(), productNames.end());
        for (const auto& pn : productNames) {
            h5::Handle pg = h5::openGroup(rg, pn.second);
            rx.products.push_back(readProduct(pg));
        }
        nuc->reactions.push_back(std::move(rx));
    }

    if (h5::exists(group, "total_nu")) {
        h5::Handle ng = h5::openGroup(group, "total_nu");
        nuc->totalNu_ = readFunction(ng, "yield");
    }

    if (h5::exists(group, "urr")) {
        h5::Handle ug = h5::openGroup(group, "urr");
        for (std::size_t t = 0; t < chosen.size(); ++t) {
            if (!h5::exists(ug, chosen[t])) continue;
            h5::Handle ut = h5::openGroup(ug, chosen[t]);
            UrrData& u = nuc->temps_[t].urr;
            u.interpolation = interpFromInt(h5::attrInt(ut, "interpolation"));
            u.inelasticFlag = h5::attrInt(ut, "inelastic");
            u.absorptionFlag = h5::attrInt(ut, "absorption");
            u.multiplySmooth = h5::attrInt(ut, "multiply_smooth") == 1;
            u.energy = h5::readVector(ut, "energy");
            const h5::Array table = h5::readDataset(ut, "table");
            const std::size_t nE = static_cast<std::size_t>(table.dims[0]);
            const std::size_t nParam = static_cast<std::size_t>(table.dims[1]);
            const std::size_t nP = static_cast<std::size_t>(table.dims[2]);
            u.nCdf = static_cast<int>(nP);
            u.cdf.resize(nE * nP);
            u.elastic.resize(nE * nP);
            u.fission.resize(nE * nP);
            u.capture.resize(nE * nP);
            auto at = [&](std::size_t e, std::size_t param, std::size_t p) { return table.data[(e * nParam + param) * nP + p]; };
            for (std::size_t e = 0; e < nE; ++e) {
                for (std::size_t p = 0; p < nP; ++p) {
                    u.cdf[e * nP + p] = at(e, 0, p);
                    u.elastic[e * nP + p] = at(e, 2, p);
                    u.fission[e * nP + p] = at(e, 3, p);
                    u.capture[e * nP + p] = at(e, 4, p);
                }
            }
            nuc->temps_[t].urrPresent = true;
        }
    }

    nuc->buildDerived();
    nuc->buildLogGrid();
    return nuc;
}

void Nuclide::buildDerived() {
    for (TempData& td : temps_) {
        const std::size_t n = td.energy.size();
        td.total.assign(n, 0.0);
        td.absorption.assign(n, 0.0);
        td.fission.assign(n, 0.0);
        td.nuFission.assign(n, 0.0);
    }
    for (std::size_t i = 0; i < reactions.size(); ++i) {
        const ReactionData& rx = reactions[i];
        reactionIndex_[rx.mt] = static_cast<int>(i);
        if (rx.redundant) continue;
        for (std::size_t t = 0; t < temps_.size(); ++t) {
            TempData& td = temps_[t];
            const std::vector<double>& values = t == 0 ? rx.xs : rx.xsMore[t - 1];
            const std::size_t j = static_cast<std::size_t>(t == 0 ? rx.threshold : rx.thresholdMore[t - 1]);
            for (std::size_t k = 0; k < values.size(); ++k) {
                td.total[j + k] += values[k];
                if (isDisappearanceMt(rx.mt)) td.absorption[j + k] += values[k];
                if (isFissionMt(rx.mt)) {
                    td.fission[j + k] += values[k];
                    td.absorption[j + k] += values[k];
                }
            }
        }
        if (isFissionMt(rx.mt)) {
            fissionable = true;
            fissionReactions.push_back(static_cast<int>(i));
            if (rx.mt == 19) hasPartialFission = true;
        }
        if (isInelasticScatterMt(rx.mt)) inelasticReactions.push_back(static_cast<int>(i));
    }
    if (fissionable) {
        for (const ReactionProduct& p : reactions[static_cast<std::size_t>(fissionReactions[0])].products)
            if (p.mode == EmissionMode::Delayed) ++nPrecursor;
        for (TempData& td : temps_)
            for (std::size_t i = 0; i < td.energy.size(); ++i) td.nuFission[i] = nu(td.energy[i], EmissionMode::Total) * td.fission[i];
    }
    if (temps_[0].urrPresent && temps_[0].urr.inelasticFlag >= 0) {
        const auto it = reactionIndex_.find(temps_[0].urr.inelasticFlag);
        urrInelasticReaction_ = it == reactionIndex_.end() ? -1 : it->second;
    }
}

void Nuclide::buildPhotonProduction() {
    for (std::size_t t = 0; t < temps_.size(); ++t) {
        TempData& td = temps_[t];
        td.photonProd.assign(td.energy.size(), 0.0);
        for (const ReactionData& rx : reactions) {
            const std::vector<double>& values = t == 0 ? rx.xs : rx.xsMore[t - 1];
            const std::size_t j = static_cast<std::size_t>(t == 0 ? rx.threshold : rx.thresholdMore[t - 1]);
            for (const ReactionProduct& product : rx.products) {
                if (!product.photon || !product.yield) continue;
                for (std::size_t k = 0; k < values.size(); ++k) td.photonProd[j + k] += values[k] * (*product.yield)(td.energy[j + k]);
            }
        }
    }
}

void Nuclide::samplePhotonProduct(const MicroXs& micro, double energy, std::uint64_t* seed, int* reactionIndex, int* productIndex) const {
    const double cutoff = prn(seed) * micro.photonProd;
    double prob = 0.0;
    for (std::size_t i = 0; i < reactions.size(); ++i) {
        const ReactionData& rx = reactions[i];
        const double xs = rx.xsAt(micro.indexGrid, micro.interpFactor, micro.indexTemp);
        if (xs == 0.0) continue;
        for (std::size_t j = 0; j < rx.products.size(); ++j) {
            const ReactionProduct& product = rx.products[j];
            if (!product.photon || !product.yield) continue;
            prob += (*product.yield)(energy) * xs;
            *reactionIndex = static_cast<int>(i);
            *productIndex = static_cast<int>(j);
            if (prob > cutoff) return;
        }
    }
}

void Nuclide::buildLogGrid() {
    const int m = kLogBins;
    const double spacing = logSpacing();
    for (TempData& td : temps_) {
        td.logIndex.assign(static_cast<std::size_t>(m) + 1, 0);
        int j = 0;
        for (int k = 0; k <= m; ++k) {
            const double mesh = k * spacing;
            while (std::log(td.energy[static_cast<std::size_t>(j) + 1] / kEnergyMin) <= mesh) {
                if (static_cast<std::size_t>(j) + 2 == td.energy.size()) break;
                ++j;
            }
            td.logIndex[static_cast<std::size_t>(k)] = j;
        }
    }
}

const ReactionData* Nuclide::reaction(int mt) const {
    const auto it = reactionIndex_.find(mt);
    return it == reactionIndex_.end() ? nullptr : &reactions[static_cast<std::size_t>(it->second)];
}

double Nuclide::nu(double e, EmissionMode mode, int group) const {
    if (!fissionable) return 0.0;
    const ReactionData& rx = reactions[static_cast<std::size_t>(fissionReactions[0])];
    switch (mode) {
    case EmissionMode::Prompt:
        return (*rx.products[0].yield)(e);
    case EmissionMode::Delayed: {
        if (nPrecursor <= 0) return 0.0;
        if (group >= 1 && group < static_cast<int>(rx.products.size())) return (*rx.products[static_cast<std::size_t>(group)].yield)(e);
        double total = 0.0;
        for (std::size_t i = 1; i < rx.products.size(); ++i) {
            const ReactionProduct& p = rx.products[i];
            if (p.neutron && p.mode == EmissionMode::Delayed) total += (*p.yield)(e);
        }
        return total;
    }
    case EmissionMode::Total:
        if (totalNu_) return (*totalNu_)(e);
        return (*rx.products[0].yield)(e);
    }
    return 0.0;
}

void Nuclide::calculateXs(double e, std::uint64_t urrSeed, int index, MicroXs& micro) const { calculateXs(e, urrSeed, index, nullptr, 0.0, micro); }

void Nuclide::calculateXs(double e, std::uint64_t urrSeed, int index, const ThermalScattering* sab, double sabFraction, MicroXs& micro,
                          const TempSelect* select) const {
    micro.elastic = kCacheInvalid;
    int iTemp = 0;
    if (select && temps_.size() > 1) iTemp = nuclideTemperatureIndex(kTs, select->kT, select->interpolate, select->seed);
    const TempData& td = temps_[static_cast<std::size_t>(iTemp)];
    const std::vector<double>& energy = td.energy;
    int iGrid;
    if (e < energy.front()) {
        iGrid = 0;
    } else if (e > energy.back()) {
        iGrid = static_cast<int>(energy.size()) - 2;
    } else {
        const int u = logUnionIndex(e);
        const int low = td.logIndex[static_cast<std::size_t>(u)];
        const int high = td.logIndex[static_cast<std::size_t>(u) + 1] + 1;
        const double* first = &energy[static_cast<std::size_t>(low)];
        const double* last = energy.data() + high;
        int offset;
        if (*first == e) offset = 0;
        else offset = static_cast<int>(std::lower_bound(first, last, e) - first) - 1;
        iGrid = low + std::max(0, offset);
    }
    if (energy[static_cast<std::size_t>(iGrid)] == energy[static_cast<std::size_t>(iGrid) + 1]) ++iGrid;
    const std::size_t g = static_cast<std::size_t>(iGrid);
    const double f = (e - energy[g]) / (energy[g + 1] - energy[g]);
    micro.indexGrid = iGrid;
    micro.indexTemp = iTemp;
    micro.interpFactor = f;
    micro.total = (1.0 - f) * td.total[g] + f * td.total[g + 1];
    micro.absorption = (1.0 - f) * td.absorption[g] + f * td.absorption[g + 1];
    if (fissionable) {
        micro.fission = (1.0 - f) * td.fission[g] + f * td.fission[g + 1];
        micro.nuFission = (1.0 - f) * td.nuFission[g] + f * td.nuFission[g + 1];
    } else {
        micro.fission = 0.0;
        micro.nuFission = 0.0;
    }
    micro.photonProd = td.photonProd.empty() ? 0.0 : (1.0 - f) * td.photonProd[g] + f * td.photonProd[g + 1];
    micro.useSab = false;
    micro.thermal = 0.0;
    micro.thermalElastic = 0.0;
    if (sab) calculateSabXs(e, *sab, sabFraction, micro, select);
    micro.useUrr = false;
    if (td.urrPresent && td.urr.inBounds(e)) calculateUrr(e, urrSeed, index, micro);
    micro.lastEnergy = e;
    micro.lastSab = sab;
    micro.lastSabFraction = sabFraction;
    micro.lastKt = select ? select->kT : -1.0;
}

void Nuclide::calculateSabXs(double e, const ThermalScattering& sab, double sabFraction, MicroXs& micro, const TempSelect* select) const {
    double elastic, inelastic;
    int sabTemp = 0;
    if (select && sab.temperatureCount() > 1) sabTemp = sab.selectTemperature(select->kT, select->interpolate, select->seed);
    sab.calculateXs(e, elastic, inelastic, sabTemp);
    micro.sabTemp = sabTemp;
    micro.useSab = true;
    micro.thermal = sabFraction * (elastic + inelastic);
    micro.thermalElastic = sabFraction * elastic;
    const ReactionData* rx = reaction(2);
    const double free = rx ? rx->xsAt(micro.indexGrid, micro.interpFactor, micro.indexTemp) : 0.0;
    micro.total = micro.total + micro.thermal - sabFraction * free;
    micro.elastic = micro.thermal + (1.0 - sabFraction) * free;
}

double Nuclide::elasticXs0K(double e) const {
    const std::vector<double>& en = energy0K;
    int i;
    if (e < en.front()) {
        i = 0;
    } else if (e > en.back()) {
        i = static_cast<int>(en.size()) - 2;
    } else if (en.front() == e) {
        i = 0;
    } else {
        i = std::max(0, static_cast<int>(std::lower_bound(en.begin(), en.end(), e) - en.begin()) - 1);
    }
    if (en[static_cast<std::size_t>(i)] == en[static_cast<std::size_t>(i) + 1]) ++i;
    const std::size_t k = static_cast<std::size_t>(i);
    const double f = (e - en[k]) / (en[k + 1] - en[k]);
    return (1.0 - f) * elastic0K[k] + f * elastic0K[k + 1];
}

double Nuclide::elasticXs(const MicroXs& micro) const {
    if (micro.elastic >= 0.0) return micro.elastic;
    const ReactionData* rx = reaction(2);
    return rx ? rx->xsAt(micro.indexGrid, micro.interpFactor, micro.indexTemp) : 0.0;
}

void Nuclide::calculateUrr(double e, std::uint64_t urrSeed, int index, MicroXs& micro) const {
    micro.useUrr = true;
    const UrrData& u = temps_[static_cast<std::size_t>(micro.indexTemp)].urr;
    int iEnergy = (e == u.energy.front()) ? 0 : static_cast<int>(std::lower_bound(u.energy.begin(), u.energy.end(), e) - u.energy.begin()) - 1;
    iEnergy = std::max(0, iEnergy);
    std::uint64_t fseed = futureSeed(static_cast<std::uint64_t>(index), urrSeed);
    const double r = prn(&fseed);
    const std::size_t nP = static_cast<std::size_t>(u.nCdf);
    const double* c0 = &u.cdf[static_cast<std::size_t>(iEnergy) * nP];
    const double* c1 = &u.cdf[static_cast<std::size_t>(iEnergy + 1) * nP];
    const int iLow = static_cast<int>(std::upper_bound(c0, c0 + nP, r) - c0);
    const int iUp = static_cast<int>(std::upper_bound(c1, c1 + nP, r) - c1);
    const std::size_t a = static_cast<std::size_t>(iEnergy) * nP + static_cast<std::size_t>(iLow);
    const std::size_t b = static_cast<std::size_t>(iEnergy + 1) * nP + static_cast<std::size_t>(iUp);
    double elastic = 0.0, fission = 0.0, capture = 0.0;
    const double e0 = u.energy[static_cast<std::size_t>(iEnergy)];
    const double e1 = u.energy[static_cast<std::size_t>(iEnergy) + 1];
    if (u.interpolation == Interp::LinLin) {
        const double f = (e - e0) / (e1 - e0);
        elastic = (1.0 - f) * u.elastic[a] + f * u.elastic[b];
        fission = (1.0 - f) * u.fission[a] + f * u.fission[b];
        capture = (1.0 - f) * u.capture[a] + f * u.capture[b];
    } else {
        const double f = std::log(e / e0) / std::log(e1 / e0);
        auto loglog = [&](double x0, double x1) { return (x0 > 0.0 && x1 > 0.0) ? std::exp((1.0 - f) * std::log(x0) + f * std::log(x1)) : 0.0; };
        elastic = loglog(u.elastic[a], u.elastic[b]);
        fission = loglog(u.fission[a], u.fission[b]);
        capture = loglog(u.capture[a], u.capture[b]);
    }
    double inelastic = 0.0;
    if (urrInelasticReaction_ >= 0) inelastic = reactions[static_cast<std::size_t>(urrInelasticReaction_)].xsAt(micro.indexGrid, micro.interpFactor, micro.indexTemp);
    if (u.multiplySmooth) {
        const double smoothElastic = elasticXs(micro);
        elastic *= smoothElastic;
        capture *= (micro.absorption - micro.fission);
        fission *= micro.fission;
    }
    elastic = std::max(elastic, 0.0);
    fission = std::max(fission, 0.0);
    capture = std::max(capture, 0.0);
    micro.elastic = elastic;
    micro.absorption = capture + fission;
    micro.fission = fission;
    micro.total = elastic + inelastic + capture + fission;
    if (fissionable) micro.nuFission = nu(e, EmissionMode::Total) * micro.fission;
}

}
