#include "transport/Functions.h"

#include <algorithm>
#include <cmath>

namespace keff::transport {

Interp interpFromInt(int code) {
    switch (code % 10) {
    case 1: return Interp::Histogram;
    case 2: return Interp::LinLin;
    case 3: return Interp::LinLog;
    case 4: return Interp::LogLin;
    case 5: return Interp::LogLog;
    default: throw std::runtime_error("Invalid interpolation code");
    }
}

int lowerBoundIndex(const std::vector<double>& x, double value) {
    const int n = static_cast<int>(x.size());
    if (n < 2 || value <= x.front()) return 0;
    if (value >= x.back()) return n - 2;
    return static_cast<int>(std::upper_bound(x.begin(), x.end(), value) - x.begin()) - 1;
}

int lowerBoundIndexExact(const std::vector<double>& x, double value) {
    if (x.empty()) return -1;
    if (x.front() == value) return 0;
    return static_cast<int>(std::lower_bound(x.begin(), x.end(), value) - x.begin()) - 1;
}

void energyIndex(const std::vector<double>& energies, double energy, int& index, double& fraction) {
    const int n = static_cast<int>(energies.size());
    index = 0;
    fraction = 0.0;
    if (n < 2 || energy < energies.front()) return;
    index = static_cast<int>(std::upper_bound(energies.begin(), energies.end(), energy) - energies.begin()) - 1;
    if (index < n - 1) {
        fraction = (energy - energies[static_cast<std::size_t>(index)]) / (energies[static_cast<std::size_t>(index) + 1] - energies[static_cast<std::size_t>(index)]);
    } else {
        index = n - 2;
        fraction = 1.0;
    }
}

double expRel(double x) { return std::abs(x) < 1e-8 ? 1.0 + 0.5 * x : std::expm1(x) / x; }

double log1pRel(double x) { return std::abs(x) < 1e-8 ? 1.0 - 0.5 * x : std::log1p(x) / x; }

Tabulated1D::Tabulated1D(hid_t dataset) {
    breakpoints_ = h5::attrInts(dataset, "breakpoints");
    for (int& b : breakpoints_) --b;
    for (int i : h5::attrInts(dataset, "interpolation")) interpolation_.push_back(interpFromInt(i));
    const h5::Array a = h5::readDataset(dataset);
    const std::size_t n = a.cols();
    x_.assign(a.data.begin(), a.data.begin() + static_cast<std::ptrdiff_t>(n));
    y_.assign(a.data.begin() + static_cast<std::ptrdiff_t>(n), a.data.begin() + static_cast<std::ptrdiff_t>(2 * n));
}

double Tabulated1D::operator()(double x) const {
    const int n = static_cast<int>(x_.size());
    if (x < x_.front()) return y_.front();
    if (x > x_.back()) return y_.back();
    const int i = lowerBoundIndex(x_, x);
    Interp interp = Interp::LinLin;
    if (!breakpoints_.empty()) {
        interp = interpolation_.front();
        for (std::size_t j = 0; j < breakpoints_.size(); ++j) {
            if (i < breakpoints_[j]) {
                interp = interpolation_[j];
                break;
            }
        }
    }
    if (interp == Interp::Histogram) return y_[static_cast<std::size_t>(i)];
    const double x0 = x_[static_cast<std::size_t>(i)], x1 = x_[static_cast<std::size_t>(i) + 1];
    const double y0 = y_[static_cast<std::size_t>(i)], y1 = y_[static_cast<std::size_t>(i) + 1];
    (void)n;
    double r;
    switch (interp) {
    case Interp::LinLin:
        r = (x - x0) / (x1 - x0);
        return y0 + r * (y1 - y0);
    case Interp::LinLog:
        r = std::log(x / x0) / std::log(x1 / x0);
        return y0 + r * (y1 - y0);
    case Interp::LogLin:
        r = (x - x0) / (x1 - x0);
        return y0 * std::exp(r * std::log(y1 / y0));
    case Interp::LogLog:
        r = std::log(x / x0) / std::log(x1 / x0);
        return y0 * std::exp(r * std::log(y1 / y0));
    default:
        return y0;
    }
}

Polynomial::Polynomial(hid_t dataset) { coefficients_ = h5::readDataset(dataset).data; }

double Polynomial::operator()(double x) const {
    double y = 0.0;
    for (auto c = coefficients_.rbegin(); c != coefficients_.rend(); ++c) y = y * x + *c;
    return y;
}

Sum1D::Sum1D(hid_t group) {
    const int n = h5::attrInt(group, "n");
    for (int i = 0; i < n; ++i) functions_.push_back(readFunction(group, "func_" + std::to_string(i + 1)));
}

double Sum1D::operator()(double x) const {
    double result = 0.0;
    for (const auto& f : functions_) result += (*f)(x);
    return result;
}

CoherentElasticXs::CoherentElasticXs(hid_t dataset) {
    const h5::Array a = h5::readDataset(dataset);
    const std::size_t n = a.cols();
    braggEdges_.assign(a.data.begin(), a.data.begin() + static_cast<std::ptrdiff_t>(n));
    factors_.assign(a.data.begin() + static_cast<std::ptrdiff_t>(n), a.data.begin() + static_cast<std::ptrdiff_t>(2 * n));
}

double CoherentElasticXs::operator()(double e) const {
    if (braggEdges_.empty() || e < braggEdges_.front()) return 0.0;
    const int i = lowerBoundIndexExact(braggEdges_, e);
    return factors_[static_cast<std::size_t>(i)] / e;
}

IncoherentElasticXs::IncoherentElasticXs(hid_t dataset) {
    const h5::Array a = h5::readDataset(dataset);
    boundXs_ = a.data.at(0);
    debyeWaller_ = a.data.at(1);
}

double IncoherentElasticXs::operator()(double e) const {
    const double w = debyeWaller_;
    return boundXs_ / 2.0 * ((1.0 - std::exp(-4.0 * e * w)) / (2.0 * e * w));
}

std::unique_ptr<Function1D> readFunction(hid_t group, const std::string& name) {
    const bool isGroup = [&] {
        h5::Handle probe(H5Oopen(group, name.c_str(), H5P_DEFAULT), H5Oclose);
        return H5Iget_type(probe) == H5I_GROUP;
    }();
    h5::Handle obj(H5Oopen(group, name.c_str(), H5P_DEFAULT), H5Oclose);
    const std::string type = h5::attrString(obj, "type");
    (void)isGroup;
    if (type == "Tabulated1D") return std::make_unique<Tabulated1D>(obj);
    if (type == "Polynomial") return std::make_unique<Polynomial>(obj);
    if (type == "Sum") return std::make_unique<Sum1D>(obj);
    if (type == "CoherentElastic") return std::make_unique<CoherentElasticXs>(obj);
    if (type == "IncoherentElastic") return std::make_unique<IncoherentElasticXs>(obj);
    throw std::runtime_error("Unsupported function type: " + type);
}

Tabular::Tabular(const double* x, const double* p, int n, Interp interp, const double* c) : interp_(interp) {
    x_.assign(x, x + n);
    p_.assign(p, p + n);
    if (c) {
        c_.assign(c, c + n);
    } else {
        c_.assign(static_cast<std::size_t>(n), 0.0);
        for (int i = 1; i < n; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);
            const double dx = x_[k] - x_[k - 1];
            switch (interp_) {
            case Interp::Histogram: c_[k] = c_[k - 1] + p_[k - 1] * dx; break;
            case Interp::LinLin: c_[k] = c_[k - 1] + 0.5 * (p_[k - 1] + p_[k]) * dx; break;
            case Interp::LogLin: {
                const double m = std::log(p_[k] / p_[k - 1]) / dx;
                c_[k] = c_[k - 1] + p_[k - 1] * dx * expRel(m * dx);
                break;
            }
            case Interp::LogLog: {
                const double lx = std::log(x_[k] / x_[k - 1]);
                const double m = std::log((x_[k] * p_[k]) / (x_[k - 1] * p_[k - 1])) / lx;
                c_[k] = c_[k - 1] + x_[k - 1] * p_[k - 1] * lx * expRel(m * lx);
                break;
            }
            default: c_[k] = c_[k - 1] + 0.5 * (p_[k - 1] + p_[k]) * dx; break;
            }
        }
    }
    const double integral = c_.back();
    if (integral > 0.0) {
        for (int i = 0; i < n; ++i) {
            p_[static_cast<std::size_t>(i)] /= integral;
            c_[static_cast<std::size_t>(i)] /= integral;
        }
    }
}

double Tabular::sample(std::uint64_t* seed) const {
    const double c = prn(seed);
    const auto it = std::lower_bound(c_.begin() + 1, c_.end(), c);
    int i = static_cast<int>(it - c_.begin()) - 1;
    const int n = static_cast<int>(x_.size());
    if (i >= n - 1) i = n - 2;
    const std::size_t k = static_cast<std::size_t>(i);
    const double ci = c_[k], xi = x_[k], pi = p_[k];
    if (interp_ == Interp::Histogram) return pi > 0.0 ? xi + (c - ci) / pi : xi;
    const double xi1 = x_[k + 1], pi1 = p_[k + 1];
    if (interp_ == Interp::LinLin) {
        const double m = (pi1 - pi) / (xi1 - xi);
        if (m == 0.0) return xi + (c - ci) / pi;
        return xi + (std::sqrt(std::max(0.0, pi * pi + 2.0 * m * (c - ci))) - pi) / m;
    }
    if (interp_ == Interp::LogLin) {
        const double m = std::log(pi1 / pi) / (xi1 - xi);
        const double f = (c - ci) / pi;
        return xi + f * log1pRel(m * f);
    }
    const double m = std::log((xi1 * pi1) / (xi * pi)) / std::log(xi1 / xi);
    const double f = (c - ci) / (pi * xi);
    return xi * std::exp(f * log1pRel(m * f));
}

double Tabular::evaluate(double x) const {
    if (interp_ == Interp::Histogram) {
        const int i = static_cast<int>(std::upper_bound(x_.begin(), x_.end(), x) - x_.begin()) - 1;
        if (i < 0 || i >= static_cast<int>(p_.size())) return 0.0;
        return p_[static_cast<std::size_t>(i)];
    }
    const int i = static_cast<int>(std::lower_bound(x_.begin(), x_.end(), x) - x_.begin()) - 1;
    if (i < 0 || i >= static_cast<int>(p_.size()) - 1) return 0.0;
    const std::size_t k = static_cast<std::size_t>(i);
    const double t = (x - x_[k]) / (x_[k + 1] - x_[k]);
    return (1 - t) * p_[k] + t * p_[k + 1];
}

}
