#include "transport/Distributions.h"

#include <algorithm>
#include <cmath>

namespace keff::transport {

namespace {

constexpr double kPi = 3.14159265358979323846;

double rowAt(const h5::Array& a, std::size_t row, std::size_t col) { return a.at(row, col); }

IncidentGrid gridFrom(hid_t dset) {
    IncidentGrid g;
    const std::vector<int> flat = h5::attrInts(dset, "interpolation");
    const std::size_t n = flat.size() / 2;
    for (std::size_t i = 0; i < n; ++i) g.breakpoints.push_back(flat[i]);
    for (std::size_t i = 0; i < n; ++i) g.interpolation.push_back(interpFromInt(flat[n + i]));
    g.energy = h5::readDataset(dset).data;
    return g;
}

std::vector<OutgoingTable> tablesFrom(hid_t dset, std::size_t nEnergy) {
    const std::vector<int> offsets = h5::attrInts(dset, "offsets");
    const std::vector<int> interp = h5::attrInts(dset, "interpolation");
    const std::vector<int> nDiscrete = h5::attrInts(dset, "n_discrete_lines");
    const h5::Array eout = h5::readDataset(dset);
    const std::size_t cols = eout.cols();
    const std::size_t rows = eout.rows();
    std::vector<OutgoingTable> tables;
    for (std::size_t i = 0; i < nEnergy; ++i) {
        const std::size_t j = static_cast<std::size_t>(offsets[i]);
        const std::size_t n = (i + 1 < nEnergy ? static_cast<std::size_t>(offsets[i + 1]) : cols) - j;
        OutgoingTable t;
        t.interpolation = interpFromInt(interp[i]);
        t.nDiscrete = nDiscrete[i];
        t.energyOut.resize(n);
        t.p.resize(n);
        t.c.resize(n);
        if (rows >= 5) {
            t.r.resize(n);
            t.a.resize(n);
        }
        for (std::size_t k = 0; k < n; ++k) {
            t.energyOut[k] = rowAt(eout, 0, j + k);
            t.p[k] = rowAt(eout, 1, j + k);
            t.c[k] = rowAt(eout, 2, j + k);
            if (rows >= 5) {
                t.r[k] = rowAt(eout, 3, j + k);
                t.a[k] = rowAt(eout, 4, j + k);
            }
        }
        tables.push_back(std::move(t));
    }
    return tables;
}

double sampleLinear(const OutgoingTable& t, int k, double ck, double r1) {
    const std::size_t kk = static_cast<std::size_t>(k);
    const double e0 = t.energyOut[kk];
    const double p0 = t.p[kk];
    if (t.interpolation == Interp::Histogram) return p0 > 0.0 ? e0 + (r1 - ck) / p0 : e0;
    const double e1 = t.energyOut[kk + 1];
    const double p1 = t.p[kk + 1];
    if (e0 == e1) return e0;
    const double frac = (p1 - p0) / (e1 - e0);
    if (frac == 0.0) return e0 + (r1 - ck) / p0;
    return e0 + (std::sqrt(std::max(0.0, p0 * p0 + 2.0 * frac * (r1 - ck))) - p0) / frac;
}

struct SequentialSample {
    double energyOut = 0.0;
    int l = 0;
    int k = 0;
    double ck = 0.0;
    double ck1 = INFINITY;
    double r1 = 0.0;
    double rawEnergy = 0.0;
};

SequentialSample sampleSequential(const std::vector<OutgoingTable>& tables, const IncidentGrid& grid, double energyIn, std::uint64_t* seed) {
    int i;
    double r;
    energyIndex(grid.energy, energyIn, i, r);
    const int l = r > prn(seed) ? i + 1 : i;
    const OutgoingTable& ti = tables[static_cast<std::size_t>(i)];
    const OutgoingTable& ti1 = tables[static_cast<std::size_t>(i) + 1];
    const OutgoingTable& tl = tables[static_cast<std::size_t>(l)];
    const double Ei1 = ti.energyOut[static_cast<std::size_t>(ti.nDiscrete)];
    const double EiK = ti.energyOut.back();
    const double Ei11 = ti1.energyOut[static_cast<std::size_t>(ti1.nDiscrete)];
    const double Ei1K = ti1.energyOut.back();
    const double E1 = Ei1 + r * (Ei11 - Ei1);
    const double EK = EiK + r * (Ei1K - EiK);
    const int nOut = static_cast<int>(tl.energyOut.size());
    const int nDiscrete = tl.nDiscrete;
    const double r1 = prn(seed);
    SequentialSample s;
    s.l = l;
    double ck = tl.c[0];
    int k = 0;
    int end = nOut - 2;
    for (int j = 0; j < nDiscrete; ++j) {
        k = j;
        ck = tl.c[static_cast<std::size_t>(k)];
        if (r1 < ck) {
            end = j;
            break;
        }
    }
    double ck1 = INFINITY;
    for (int j = nDiscrete; j < end; ++j) {
        k = j;
        ck1 = tl.c[static_cast<std::size_t>(k) + 1];
        if (r1 < ck1) break;
        k = j + 1;
        ck = ck1;
    }
    s.k = k;
    s.ck = ck;
    s.ck1 = ck1;
    s.r1 = r1;
    if (k < nDiscrete) {
        s.energyOut = tl.energyOut[static_cast<std::size_t>(k)];
        s.rawEnergy = s.energyOut;
    } else {
        double eout = sampleLinear(tl, k, ck, r1);
        s.rawEnergy = eout;
        if (l == i) eout = E1 + (eout - Ei1) * (EK - E1) / (EiK - Ei1);
        else eout = E1 + (eout - Ei11) * (EK - E1) / (Ei1K - Ei11);
        s.energyOut = eout;
    }
    return s;
}

}

IncidentGrid readIncidentGrid(hid_t group) {
    h5::Handle dset = h5::openDataset(group, "energy");
    return gridFrom(dset);
}

AngleDistribution::AngleDistribution(hid_t group) {
    energy_ = h5::readVector(group, "energy");
    h5::Handle dset = h5::openDataset(group, "mu");
    const std::vector<int> offsets = h5::attrInts(dset, "offsets");
    const std::vector<int> interp = h5::attrInts(dset, "interpolation");
    const h5::Array temp = h5::readDataset(dset);
    const std::size_t nEnergy = energy_.size();
    for (std::size_t i = 0; i < nEnergy; ++i) {
        const std::size_t j = static_cast<std::size_t>(offsets[i]);
        const std::size_t n = (i + 1 < nEnergy ? static_cast<std::size_t>(offsets[i + 1]) : temp.cols()) - j;
        std::vector<double> x(n), p(n), c(n);
        for (std::size_t k = 0; k < n; ++k) {
            x[k] = temp.at(0, j + k);
            p[k] = temp.at(1, j + k);
            c[k] = temp.at(2, j + k);
        }
        distribution_.emplace_back(x.data(), p.data(), static_cast<int>(n), interpFromInt(interp[i]), c.data());
    }
}

double AngleDistribution::sample(double energy, std::uint64_t* seed) const {
    int i;
    double r;
    energyIndex(energy_, energy, i, r);
    if (r > prn(seed)) ++i;
    double mu = distribution_[static_cast<std::size_t>(i)].sample(seed);
    if (std::abs(mu) > 1.0) mu = std::copysign(1.0, mu);
    return mu;
}

LevelInelastic::LevelInelastic(hid_t group) {
    threshold_ = h5::attrDouble(group, "threshold");
    massRatio_ = h5::attrDouble(group, "mass_ratio");
}

double LevelInelastic::sample(double energyIn, std::uint64_t*) const { return massRatio_ * (energyIn - threshold_); }

ContinuousTabular::ContinuousTabular(hid_t group) {
    grid_ = readIncidentGrid(group);
    h5::Handle dset = h5::openDataset(group, "distribution");
    tables_ = tablesFrom(dset, grid_.energy.size());
}

double ContinuousTabular::sample(double energyIn, std::uint64_t* seed) const {
    const bool histogram = grid_.breakpoints.size() == 1 && grid_.interpolation[0] == Interp::Histogram;
    int i;
    double r;
    energyIndex(grid_.energy, energyIn, i, r);
    const int l = histogram ? i : (r > prn(seed) ? i + 1 : i);
    const OutgoingTable& tl = tables_[static_cast<std::size_t>(l)];
    int nOut = static_cast<int>(tl.energyOut.size());
    int nDiscrete = tl.nDiscrete;
    const double r1 = prn(seed);
    const std::vector<double>& cdf = tl.c;
    double ck = cdf[0];
    int k = 0;
    int end = nOut - 2;
    if (nDiscrete > 0) {
        k = static_cast<int>(std::upper_bound(cdf.begin(), cdf.begin() + nDiscrete, r1) - cdf.begin());
        if (k < nDiscrete) end = k;
        else k = nDiscrete - 1;
        ck = cdf[static_cast<std::size_t>(k)];
    }
    if (nDiscrete < end) {
        k = static_cast<int>(std::upper_bound(cdf.begin() + nDiscrete + 1, cdf.begin() + end + 1, r1) - cdf.begin()) - 1;
        ck = cdf[static_cast<std::size_t>(k)];
    }
    const double Elk = tl.energyOut[static_cast<std::size_t>(k)];
    if (k < nDiscrete) return Elk;
    const double plk = tl.p[static_cast<std::size_t>(k)];
    double Eout;
    if (tl.interpolation == Interp::Histogram) {
        Eout = plk > 0.0 ? Elk + (r1 - ck) / plk : Elk;
    } else if (tl.interpolation == Interp::LinLin) {
        const double Elk1 = tl.energyOut[static_cast<std::size_t>(k) + 1];
        const double plk1 = tl.p[static_cast<std::size_t>(k) + 1];
        if (Elk != Elk1) {
            const double frac = (plk1 - plk) / (Elk1 - Elk);
            if (frac == 0.0) Eout = Elk + (r1 - ck) / plk;
            else Eout = Elk + (std::sqrt(std::max(0.0, plk * plk + 2.0 * frac * (r1 - ck))) - plk) / frac;
        } else {
            Eout = Elk;
        }
    } else {
        throw std::runtime_error("Unexpected interpolation for continuous energy distribution");
    }
    if (!histogram && nOut > 1) {
        const OutgoingTable& ti = tables_[static_cast<std::size_t>(i)];
        const OutgoingTable& ti1 = tables_[static_cast<std::size_t>(i) + 1];
        nOut = static_cast<int>(ti.energyOut.size());
        nDiscrete = ti.nDiscrete;
        const double Ei1 = ti.energyOut[static_cast<std::size_t>(nDiscrete)];
        const double EiK = ti.energyOut[static_cast<std::size_t>(nOut) - 1];
        nOut = static_cast<int>(ti1.energyOut.size());
        nDiscrete = ti1.nDiscrete;
        const double Ei11 = ti1.energyOut[static_cast<std::size_t>(nDiscrete)];
        const double Ei1K = ti1.energyOut[static_cast<std::size_t>(nOut) - 1];
        const double E1 = Ei1 + r * (Ei11 - Ei1);
        const double EK = EiK + r * (Ei1K - EiK);
        if (l == i) return E1 + (Eout - Ei1) * (EK - E1) / (EiK - Ei1);
        return E1 + (Eout - Ei11) * (EK - E1) / (Ei1K - Ei11);
    }
    return Eout;
}

MaxwellEnergy::MaxwellEnergy(hid_t group) {
    u_ = h5::attrDouble(group, "u");
    h5::Handle d = h5::openDataset(group, "theta");
    theta_ = std::make_unique<Tabulated1D>(d);
}

double MaxwellEnergy::sample(double energyIn, std::uint64_t* seed) const {
    const double theta = (*theta_)(energyIn);
    while (true) {
        const double e = maxwellSpectrum(theta, seed);
        if (e <= energyIn - u_) return e;
    }
}

Evaporation::Evaporation(hid_t group) {
    u_ = h5::attrDouble(group, "u");
    h5::Handle d = h5::openDataset(group, "theta");
    theta_ = std::make_unique<Tabulated1D>(d);
}

double Evaporation::sample(double energyIn, std::uint64_t* seed) const {
    const double theta = (*theta_)(energyIn);
    const double y = (energyIn - u_) / theta;
    const double v = 1.0 - std::exp(-y);
    double x;
    while (true) {
        x = -std::log((1.0 - v * prn(seed)) * (1.0 - v * prn(seed)));
        if (x <= y) break;
    }
    return x * theta;
}

WattEnergy::WattEnergy(hid_t group) {
    u_ = h5::attrDouble(group, "u");
    h5::Handle da = h5::openDataset(group, "a");
    a_ = std::make_unique<Tabulated1D>(da);
    h5::Handle db = h5::openDataset(group, "b");
    b_ = std::make_unique<Tabulated1D>(db);
}

double WattEnergy::sample(double energyIn, std::uint64_t* seed) const {
    const double a = (*a_)(energyIn);
    const double b = (*b_)(energyIn);
    while (true) {
        const double e = wattSpectrum(a, b, seed);
        if (e <= energyIn - u_) return e;
    }
}

DiscretePhoton::DiscretePhoton(hid_t group) {
    primaryFlag_ = h5::attrInt(group, "primary_flag");
    energy_ = h5::attrDouble(group, "energy");
    awr_ = h5::attrDouble(group, "atomic_weight_ratio");
}

double DiscretePhoton::sample(double energyIn, std::uint64_t*) const {
    if (primaryFlag_ == 2) return energy_ + awr_ / (awr_ + 1.0) * energyIn;
    return energy_;
}

UncorrelatedAngleEnergy::UncorrelatedAngleEnergy(hid_t group) {
    if (h5::exists(group, "angle")) {
        h5::Handle g = h5::openGroup(group, "angle");
        angle_ = AngleDistribution(g);
    }
    if (h5::exists(group, "energy")) {
        h5::Handle g = h5::openGroup(group, "energy");
        const std::string type = h5::attrString(g, "type");
        if (type == "discrete_photon") energy_ = std::make_unique<DiscretePhoton>(g);
        else if (type == "level") energy_ = std::make_unique<LevelInelastic>(g);
        else if (type == "continuous") energy_ = std::make_unique<ContinuousTabular>(g);
        else if (type == "maxwell") energy_ = std::make_unique<MaxwellEnergy>(g);
        else if (type == "evaporation") energy_ = std::make_unique<Evaporation>(g);
        else if (type == "watt") energy_ = std::make_unique<WattEnergy>(g);
    }
}

void UncorrelatedAngleEnergy::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    if (!angle_.empty()) mu = angle_.sample(energyIn, seed);
    else mu = uniform(-1.0, 1.0, seed);
    energyOut = energy_ ? energy_->sample(energyIn, seed) : energyIn;
}

CorrelatedAngleEnergy::CorrelatedAngleEnergy(hid_t group) {
    h5::Handle dsetE = h5::openDataset(group, "energy");
    grid_ = gridFrom(dsetE);
    h5::Handle dset = h5::openDataset(group, "energy_out");
    tables_ = tablesFrom(dset, grid_.energy.size());
    const h5::Array eout = h5::readDataset(dset);
    const std::vector<int> offsets = h5::attrInts(dset, "offsets");
    const h5::Array mu = h5::readDataset(group, "mu");
    for (std::size_t i = 0; i < tables_.size(); ++i) {
        OutgoingTable& t = tables_[i];
        const std::size_t n = t.energyOut.size();
        const std::size_t base = static_cast<std::size_t>(offsets[i]);
        for (std::size_t j = 0; j < n; ++j) {
            int interpMu = static_cast<int>(std::lround(eout.at(3, base + j)));
            const int offsetMu = static_cast<int>(std::lround(eout.at(4, base + j)));
            int m;
            if (base + j + 1 < eout.cols()) m = static_cast<int>(std::lround(eout.at(4, base + j + 1))) - offsetMu;
            else m = static_cast<int>(mu.cols()) - offsetMu;
            if (interpMu == 0) interpMu = 1;
            std::vector<double> x(static_cast<std::size_t>(m)), p(static_cast<std::size_t>(m)), c(static_cast<std::size_t>(m));
            for (int q = 0; q < m; ++q) {
                x[static_cast<std::size_t>(q)] = mu.at(0, static_cast<std::size_t>(offsetMu + q));
                p[static_cast<std::size_t>(q)] = mu.at(1, static_cast<std::size_t>(offsetMu + q));
                c[static_cast<std::size_t>(q)] = mu.at(2, static_cast<std::size_t>(offsetMu + q));
            }
            t.angle.emplace_back(x.data(), p.data(), m, interpFromInt(interpMu), c.data());
        }
    }
}

void CorrelatedAngleEnergy::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    const SequentialSample s = sampleSequential(tables_, grid_, energyIn, seed);
    energyOut = s.energyOut;
    const OutgoingTable& tl = tables_[static_cast<std::size_t>(s.l)];
    const std::size_t k = static_cast<std::size_t>(s.k);
    const bool lower = s.r1 - s.ck < s.ck1 - s.r1 || tl.interpolation == Interp::Histogram;
    mu = tl.angle[lower ? k : k + 1].sample(seed);
}

KalbachMann::KalbachMann(hid_t group) {
    grid_ = readIncidentGrid(group);
    h5::Handle dset = h5::openDataset(group, "distribution");
    tables_ = tablesFrom(dset, grid_.energy.size());
}

void KalbachMann::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    const SequentialSample s = sampleSequential(tables_, grid_, energyIn, seed);
    energyOut = s.energyOut;
    const OutgoingTable& tl = tables_[static_cast<std::size_t>(s.l)];
    const std::size_t k = static_cast<std::size_t>(s.k);
    double kmR, kmA;
    if (s.k < tl.nDiscrete || tl.interpolation == Interp::Histogram) {
        kmR = tl.r[k];
        kmA = tl.a[k];
    } else {
        const double e0 = tl.energyOut[k];
        const double e1 = tl.energyOut[k + 1];
        const double f = (s.rawEnergy - e0) / (e1 - e0);
        kmR = tl.r[k] + f * (tl.r[k + 1] - tl.r[k]);
        kmA = tl.a[k] + f * (tl.a[k + 1] - tl.a[k]);
    }
    if (prn(seed) > kmR) {
        const double t = uniform(-1.0, 1.0, seed) * std::sinh(kmA);
        mu = std::log(t + std::sqrt(t * t + 1.0)) / kmA;
    } else {
        const double r1 = prn(seed);
        mu = std::log(r1 * std::exp(kmA) + (1.0 - r1) * std::exp(-kmA)) / kmA;
    }
}

NBodyPhaseSpace::NBodyPhaseSpace(hid_t group) {
    nBodies_ = h5::attrInt(group, "n_particles");
    massRatio_ = h5::attrDouble(group, "total_mass");
    awr_ = h5::attrDouble(group, "atomic_weight_ratio");
    q_ = h5::attrDouble(group, "q_value");
}

void NBodyPhaseSpace::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    mu = uniform(-1.0, 1.0, seed);
    const double ap = massRatio_;
    const double emax = (ap - 1.0) / ap * (awr_ / (awr_ + 1.0) * energyIn + q_);
    const double x = maxwellSpectrum(1.0, seed);
    double y;
    switch (nBodies_) {
    case 3: y = maxwellSpectrum(1.0, seed); break;
    case 4: {
        const double r1 = prn(seed), r2 = prn(seed), r3 = prn(seed);
        y = -std::log(r1 * r2 * r3);
        break;
    }
    case 5: {
        const double r1 = prn(seed), r2 = prn(seed), r3 = prn(seed), r4 = prn(seed), r5 = prn(seed), r6 = prn(seed);
        y = -std::log(r1 * r2 * r3 * r4) - std::log(r5) * std::pow(std::cos(kPi / 2.0 * r6), 2);
        break;
    }
    default: throw std::runtime_error("N-body phase space with more than five bodies is not supported");
    }
    energyOut = emax * (x / (x + y));
}

const AngleEnergy& ReactionProduct::chooseDistribution(double energyIn, std::uint64_t* seed) const {
    const std::size_t n = applicability.size();
    if (n > 1) {
        double prob = 0.0;
        const double c = prn(seed);
        for (std::size_t i = 0; i < n; ++i) {
            prob += applicability[i](energyIn);
            if (c <= prob) return *distribution[i];
        }
    }
    return *distribution.back();
}

void ReactionProduct::sample(double energyIn, double& energyOut, double& mu, std::uint64_t* seed) const {
    chooseDistribution(energyIn, seed).sample(energyIn, energyOut, mu, seed);
}

ReactionProduct readProduct(hid_t group) {
    ReactionProduct product;
    product.neutron = h5::attrString(group, "particle") == "neutron";
    const std::string mode = h5::attrString(group, "emission_mode");
    product.mode = mode == "delayed" ? EmissionMode::Delayed : (mode == "total" ? EmissionMode::Total : EmissionMode::Prompt);
    if (product.mode == EmissionMode::Delayed) product.decayRate = h5::attrDouble(group, "decay_rate");
    product.photon = h5::attrString(group, "particle") == "photon";
    if (!product.neutron && !product.photon) return product;
    product.yield = readFunction(group, "yield");
    const int n = h5::attrInt(group, "n_distribution");
    for (int i = 0; i < n; ++i) {
        h5::Handle dgroup = h5::openGroup(group, "distribution_" + std::to_string(i));
        if (n > 1) {
            h5::Handle app = h5::openDataset(dgroup, "applicability");
            product.applicability.emplace_back(app);
        }
        const std::string type = h5::attrString(dgroup, "type");
        if (type == "uncorrelated") product.distribution.push_back(std::make_unique<UncorrelatedAngleEnergy>(dgroup));
        else if (type == "correlated") product.distribution.push_back(std::make_unique<CorrelatedAngleEnergy>(dgroup));
        else if (type == "nbody") product.distribution.push_back(std::make_unique<NBodyPhaseSpace>(dgroup));
        else if (type == "kalbach-mann") product.distribution.push_back(std::make_unique<KalbachMann>(dgroup));
    }
    return product;
}

double maxwellSpectrum(double temperature, std::uint64_t* seed) {
    const double r1 = prn(seed), r2 = prn(seed), r3 = prn(seed);
    const double c = std::cos(kPi / 2.0 * r3);
    return -temperature * (std::log(r1) + std::log(r2) * c * c);
}

double wattSpectrum(double a, double b, std::uint64_t* seed) {
    const double w = maxwellSpectrum(a, seed);
    return w + 0.25 * a * a * b + uniform(-1.0, 1.0, seed) * std::sqrt(a * a * b * w);
}

}
