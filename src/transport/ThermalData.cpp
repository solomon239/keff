#include "transport/ThermalData.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace keff::transport {

namespace {

double clampCosine(double mu) { return std::abs(mu) > 1.0 ? std::copysign(1.0, mu) : mu; }

double smearCosine(double mu, double left, double right, std::uint64_t* seed) {
    return mu + std::min(mu - left, right - mu) * (prn(seed) - 0.5);
}

}

CoherentElasticAE::CoherentElasticAE(const CoherentElasticXs* xs) : xs_(xs) {}

void CoherentElasticAE::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    energyOut = energyIn;
    const std::vector<double>& edges = xs_->braggEdges();
    const std::vector<double>& factors = xs_->factors();
    const int i = std::max(0, lowerBoundIndexExact(edges, energyIn));
    const double prob = prn(seed) * factors[static_cast<std::size_t>(i)];
    const std::size_t k = static_cast<std::size_t>(std::lower_bound(factors.begin(), factors.begin() + i, prob) - factors.begin());
    mu = 1.0 - 2.0 * edges[k] / energyIn;
}

IncoherentElasticAE::IncoherentElasticAE(hid_t group) { debyeWaller_ = h5::readScalar(group, "debye_waller"); }

void IncoherentElasticAE::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    energyOut = energyIn;
    const double c = 2.0 * energyIn * debyeWaller_;
    mu = std::log(1.0 + prn(seed) * (std::exp(2.0 * c) - 1.0)) / c - 1.0;
}

IncoherentElasticAEDiscrete::IncoherentElasticAEDiscrete(hid_t group, std::vector<double> energy) : energy_(std::move(energy)) {
    const h5::Array a = h5::readDataset(group, "mu_out");
    muOut_ = a.data;
    nMu_ = a.dims.size() > 1 ? static_cast<std::size_t>(a.dims[1]) : 0;
}

void IncoherentElasticAEDiscrete::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    int i;
    double f;
    energyIndex(energy_, energyIn, i, f);
    const std::size_t row0 = static_cast<std::size_t>(i) * nMu_;
    const std::size_t row1 = row0 + nMu_;
    const std::size_t k = std::min(static_cast<std::size_t>(prn(seed) * static_cast<double>(nMu_)), nMu_ - 1);
    mu = muOut_[row0 + k] + f * (muOut_[row1 + k] - muOut_[row0 + k]);
    const double left = (k == 0) ? -1.0 - (mu + 1.0) : muOut_[row0 + k - 1] + f * (muOut_[row1 + k - 1] - muOut_[row0 + k - 1]);
    const double right = (k == nMu_ - 1) ? 1.0 + (1.0 - mu) : muOut_[row0 + k + 1] + f * (muOut_[row1 + k + 1] - muOut_[row0 + k + 1]);
    mu = smearCosine(mu, left, right, seed);
    energyOut = energyIn;
}

IncoherentInelasticAEDiscrete::IncoherentInelasticAEDiscrete(hid_t group, std::vector<double> energy) : energy_(std::move(energy)) {
    const h5::Array eo = h5::readDataset(group, "energy_out");
    energyOut_ = eo.data;
    nOut_ = eo.dims.size() > 1 ? static_cast<std::size_t>(eo.dims[1]) : 0;
    const h5::Array mo = h5::readDataset(group, "mu_out");
    muOut_ = mo.data;
    nMu_ = mo.dims.size() > 2 ? static_cast<std::size_t>(mo.dims[2]) : 0;
    skewed_ = h5::readBool(group, "skewed");
}

void IncoherentInelasticAEDiscrete::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    int i;
    double f;
    energyIndex(energy_, energyIn, i, f);
    const int n = static_cast<int>(nOut_);
    int j;
    if (!skewed_) {
        j = static_cast<int>(prn(seed) * n);
    } else {
        const double r = prn(seed) * (n - 3);
        if (r > 1.0) j = static_cast<int>(r + 1);
        else if (r > 0.6) j = n - 2;
        else if (r > 0.5) j = n - 1;
        else if (r > 0.1) j = 1;
        else j = 0;
    }
    j = std::clamp(j, 0, n - 1);
    const std::size_t a = static_cast<std::size_t>(i) * nOut_ + static_cast<std::size_t>(j);
    const std::size_t b = static_cast<std::size_t>(i + 1) * nOut_ + static_cast<std::size_t>(j);
    energyOut = (1.0 - f) * energyOut_[a] + f * energyOut_[b];
    const std::size_t k = std::min(static_cast<std::size_t>(prn(seed) * static_cast<double>(nMu_)), nMu_ - 1);
    mu = (1.0 - f) * muOut_[a * nMu_ + k] + f * muOut_[b * nMu_ + k];
}

IncoherentInelasticAE::IncoherentInelasticAE(hid_t group) {
    const CorrelatedAngleEnergy dist(group);
    energy_ = dist.grid().energy;
    for (const OutgoingTable& t : dist.tables()) {
        EnergyTable d;
        d.nOut = t.energyOut.size();
        d.energyOut = t.energyOut;
        d.pdf = t.p;
        d.cdf = t.c;
        for (const Tabular& angle : t.angle) d.mu.push_back(angle.x());
        tables_.push_back(std::move(d));
    }
}

void IncoherentInelasticAE::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    int i;
    double f0;
    energyIndex(energy_, energyIn, i, f0);
    const int l = f0 > 0.5 ? i + 1 : i;
    const EnergyTable& t = tables_[static_cast<std::size_t>(l)];
    const int n = static_cast<int>(t.nOut);
    const double r1 = prn(seed);
    double cj = t.cdf[0];
    double cj1 = cj;
    int j;
    for (j = 0; j < n - 1; ++j) {
        cj1 = t.cdf[static_cast<std::size_t>(j) + 1];
        if (r1 < cj1) break;
        cj = cj1;
    }
    j = std::min(j, n - 2);
    const std::size_t js = static_cast<std::size_t>(j);
    const double e0 = t.energyOut[js], p0 = t.pdf[js];
    const double e1 = t.energyOut[js + 1], p1 = t.pdf[js + 1];
    const double frac = (p1 - p0) / (e1 - e0);
    double eOut;
    if (frac == 0.0) eOut = e0 + (r1 - cj) / p0;
    else eOut = e0 + (std::sqrt(std::max(0.0, p0 * p0 + 2.0 * frac * (r1 - cj))) - p0) / frac;
    const double el = energy_[static_cast<std::size_t>(l)];
    if (eOut < 0.5 * el) eOut *= 2.0 * energyIn / el - 1.0;
    else eOut += energyIn - el;
    energyOut = eOut;
    const double f = (r1 - cj) / (cj1 - cj);
    const std::size_t nMu = t.mu[0].size();
    const std::size_t k = std::min(static_cast<std::size_t>(prn(seed) * static_cast<double>(nMu)), nMu - 1);
    const std::vector<double>& m0 = t.mu[js];
    const std::vector<double>& m1 = t.mu[js + 1];
    mu = m0[k] + f * (m1[k] - m0[k]);
    const double left = (k == 0) ? -1.0 - (mu + 1.0) : m0[k - 1] + f * (m1[k - 1] - m0[k - 1]);
    const double right = (k == nMu - 1) ? 1.0 + (1.0 - mu) : m0[k + 1] + f * (m1[k + 1] - m0[k + 1]);
    mu = smearCosine(mu, left, right, seed);
}

MixedElasticAE::MixedElasticAE(hid_t group, const CoherentElasticXs* coherent, const Function1D* incoherent)
    : coherentDist_(coherent), coherentXs_(coherent), incoherentXs_(incoherent) {
    h5::Handle incoherentGroup = h5::openGroup(group, "incoherent");
    const std::string type = h5::attrString(incoherentGroup, "type");
    if (type == "incoherent_elastic") {
        incoherentDist_ = std::make_unique<IncoherentElasticAE>(incoherentGroup);
    } else if (type == "incoherent_elastic_discrete") {
        const auto* tab = dynamic_cast<const Tabulated1D*>(incoherent);
        if (!tab) throw std::runtime_error("Mixed elastic data has no tabulated incoherent cross section");
        incoherentDist_ = std::make_unique<IncoherentElasticAEDiscrete>(incoherentGroup, tab->x());
    } else {
        throw std::runtime_error("Unsupported incoherent elastic distribution: " + type);
    }
}

void MixedElasticAE::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    const double xsCoherent = (*coherentXs_)(energyIn);
    const double xsIncoherent = (*incoherentXs_)(energyIn);
    if (prn(seed) * (xsCoherent + xsIncoherent) < xsCoherent) coherentDist_.sample(energyIn, energyOut, mu, seed);
    else incoherentDist_->sample(energyIn, energyOut, mu, seed);
}

ThermalData::ThermalData(hid_t group) {
    if (h5::exists(group, "elastic")) {
        h5::Handle elastic = h5::openGroup(group, "elastic");
        elasticXs_ = readFunction(elastic, "xs");
        h5::Handle dgroup = h5::openGroup(elastic, "distribution");
        const std::string type = h5::attrString(dgroup, "type");
        if (type == "coherent_elastic") {
            const auto* xs = dynamic_cast<const CoherentElasticXs*>(elasticXs_.get());
            if (!xs) throw std::runtime_error("Coherent elastic distribution without a coherent cross section");
            elasticDist_ = std::make_unique<CoherentElasticAE>(xs);
        } else if (type == "incoherent_elastic") {
            elasticDist_ = std::make_unique<IncoherentElasticAE>(dgroup);
        } else if (type == "incoherent_elastic_discrete") {
            const auto* xs = dynamic_cast<const Tabulated1D*>(elasticXs_.get());
            if (!xs) throw std::runtime_error("Discrete incoherent elastic distribution without a tabulated cross section");
            elasticDist_ = std::make_unique<IncoherentElasticAEDiscrete>(dgroup, xs->x());
        } else if (type == "mixed_elastic") {
            const auto* sum = dynamic_cast<const Sum1D*>(elasticXs_.get());
            if (!sum || sum->count() < 2) throw std::runtime_error("Mixed elastic distribution without a summed cross section");
            const auto* coherent = dynamic_cast<const CoherentElasticXs*>(&sum->function(0));
            if (!coherent) throw std::runtime_error("Mixed elastic data must start with a coherent cross section");
            elasticDist_ = std::make_unique<MixedElasticAE>(dgroup, coherent, &sum->function(1));
        } else {
            throw std::runtime_error("Unsupported elastic distribution: " + type);
        }
    }
    if (h5::exists(group, "inelastic")) {
        h5::Handle inelastic = h5::openGroup(group, "inelastic");
        inelasticXs_ = readFunction(inelastic, "xs");
        h5::Handle dgroup = h5::openGroup(inelastic, "distribution");
        const std::string type = h5::attrString(dgroup, "type");
        if (type == "incoherent_inelastic") {
            inelasticDist_ = std::make_unique<IncoherentInelasticAE>(dgroup);
        } else if (type == "incoherent_inelastic_discrete") {
            const auto* xs = dynamic_cast<const Tabulated1D*>(inelasticXs_.get());
            if (!xs) throw std::runtime_error("Discrete inelastic distribution without a tabulated cross section");
            inelasticDist_ = std::make_unique<IncoherentInelasticAEDiscrete>(dgroup, xs->x());
        } else {
            throw std::runtime_error("Unsupported inelastic distribution: " + type);
        }
    }
    if (!inelasticXs_) throw std::runtime_error("Thermal scattering table has no inelastic data");
}

void ThermalData::calculateXs(double energy, double& elastic, double& inelastic) const {
    elastic = elasticXs_ ? (*elasticXs_)(energy) : 0.0;
    inelastic = (*inelasticXs_)(energy);
}

void ThermalData::sample(double thermalElastic, double thermal, double energy, double& energyOut, double& mu, std::uint64_t* seed) const {
    const AngleEnergy& dist = (elasticDist_ && prn(seed) < thermalElastic / thermal) ? *elasticDist_ : *inelasticDist_;
    dist.sample(energy, energyOut, mu, seed);
    mu = clampCosine(mu);
}

std::vector<int> ThermalScattering::availableTemperatures(const std::string& path, const std::string& name) {
    h5::Handle file = h5::openFile(path);
    h5::Handle group = h5::openGroup(file, name);
    h5::Handle kts = h5::openGroup(group, "kTs");
    std::vector<int> available;
    for (const std::string& entry : h5::childNames(kts)) available.push_back(static_cast<int>(std::lround(h5::readScalar(kts, entry) / 8.617333262e-5)));
    std::sort(available.begin(), available.end());
    return available;
}

std::unique_ptr<ThermalScattering> ThermalScattering::load(const std::string& path, const std::string& name, double temperatureK) {
    const std::vector<int> available = availableTemperatures(path, name);
    if (available.empty()) throw std::runtime_error("No temperatures in thermal scattering table " + name);
    h5::Handle file = h5::openFile(path);
    h5::Handle group = h5::openGroup(file, name);
    h5::Handle kts = h5::openGroup(group, "kTs");
    constexpr double kBoltzmann = 8.617333262e-5;
    int chosen = available.front();
    double bestDiff = std::numeric_limits<double>::infinity();
    for (const std::string& entry : h5::childNames(kts)) {
        const double kt = h5::readScalar(kts, entry);
        const double diff = std::abs(kt / kBoltzmann - temperatureK);
        if (diff < bestDiff) {
            bestDiff = diff;
            chosen = static_cast<int>(std::lround(kt / kBoltzmann));
        }
    }
    return loadSelected(path, name, {chosen});
}

std::unique_ptr<ThermalScattering> ThermalScattering::loadTemperatures(const std::string& path, const std::string& name, const std::vector<double>& requestedK,
                                                                       bool interpolate, double toleranceK) {
    const std::vector<int> available = availableTemperatures(path, name);
    if (interpolate && available.size() == 1) interpolate = false;
    return loadSelected(path, name, temperaturesToRead(available, requestedK, interpolate, toleranceK, name));
}

std::unique_ptr<ThermalScattering> ThermalScattering::loadSelected(const std::string& path, const std::string& name, const std::vector<int>& selected) {
    h5::Handle file = h5::openFile(path);
    h5::Handle group = h5::openGroup(file, name);
    auto table = std::make_unique<ThermalScattering>();
    table->name = name;
    table->awr = h5::attrDouble(group, "atomic_weight_ratio");
    table->energyMax = h5::attrDouble(group, "energy_max");
    table->nuclides = h5::attrStrings(group, "nuclides");
    h5::Handle kts = h5::openGroup(group, "kTs");
    constexpr double kBoltzmann = 8.617333262e-5;
    for (int t : selected) {
        const std::string key = std::to_string(t) + "K";
        table->kTs.push_back(h5::readScalar(kts, key));
        h5::Handle tg = h5::openGroup(group, key);
        table->data_.push_back(std::make_unique<ThermalData>(tg));
    }
    table->kT = table->kTs.front();
    table->temperatureK = table->kT / kBoltzmann;
    return table;
}

bool ThermalScattering::hasNuclide(const std::string& nuclide) const {
    return std::find(nuclides.begin(), nuclides.end(), nuclide) != nuclides.end();
}

}
