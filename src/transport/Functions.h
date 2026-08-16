#pragma once

#include <memory>
#include <vector>

#include "transport/Hdf5.h"
#include "transport/Rng.h"

namespace keff::transport {

enum class Interp { Histogram, LinLin, LinLog, LogLin, LogLog };

Interp interpFromInt(int code);
int lowerBoundIndex(const std::vector<double>& x, double value);
int lowerBoundIndexExact(const std::vector<double>& x, double value);
void energyIndex(const std::vector<double>& energies, double energy, int& index, double& fraction);
double expRel(double x);
double log1pRel(double x);

class Function1D {
public:
    virtual ~Function1D() = default;
    virtual double operator()(double x) const = 0;
};

class Tabulated1D : public Function1D {
public:
    explicit Tabulated1D(hid_t dataset);
    double operator()(double x) const override;
    const std::vector<double>& x() const { return x_; }
    const std::vector<double>& y() const { return y_; }

private:
    std::vector<int> breakpoints_;
    std::vector<Interp> interpolation_;
    std::vector<double> x_;
    std::vector<double> y_;
};

class Polynomial : public Function1D {
public:
    explicit Polynomial(hid_t dataset);
    explicit Polynomial(std::vector<double> coefficients) : coefficients_(std::move(coefficients)) {}
    double operator()(double x) const override;

private:
    std::vector<double> coefficients_;
};

class Sum1D : public Function1D {
public:
    explicit Sum1D(hid_t group);
    double operator()(double x) const override;
    const Function1D& function(std::size_t i) const { return *functions_[i]; }
    std::size_t count() const { return functions_.size(); }

private:
    std::vector<std::unique_ptr<Function1D>> functions_;
};

class CoherentElasticXs : public Function1D {
public:
    explicit CoherentElasticXs(hid_t dataset);
    double operator()(double e) const override;
    const std::vector<double>& braggEdges() const { return braggEdges_; }
    const std::vector<double>& factors() const { return factors_; }

private:
    std::vector<double> braggEdges_;
    std::vector<double> factors_;
};

class IncoherentElasticXs : public Function1D {
public:
    explicit IncoherentElasticXs(hid_t dataset);
    double operator()(double e) const override;

private:
    double boundXs_ = 0.0;
    double debyeWaller_ = 0.0;
};

std::unique_ptr<Function1D> readFunction(hid_t group, const std::string& name);

class Tabular {
public:
    Tabular() = default;
    Tabular(const double* x, const double* p, int n, Interp interp, const double* c);
    double sample(std::uint64_t* seed) const;
    double evaluate(double x) const;
    bool empty() const { return x_.empty(); }
    const std::vector<double>& x() const { return x_; }

private:
    std::vector<double> x_;
    std::vector<double> p_;
    std::vector<double> c_;
    Interp interp_ = Interp::Histogram;
};

}
