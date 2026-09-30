#include "model/ReactorKinetics.h"

#include <algorithm>
#include <cmath>

namespace keff {

namespace {

constexpr std::array<double, 6> kBeta = {0.000215, 0.001424, 0.001274, 0.002568, 0.000748, 0.000273};
constexpr std::array<double, 6> kLambda = {0.0124, 0.0305, 0.1111, 0.3013, 1.1361, 3.0130};
constexpr double kPi = 3.14159265358979323846;

double betaTotal() {
    double s = 0.0;
    for (double b : kBeta) s += b;
    return s;
}

}

ReactorKinetics::ReactorKinetics() { reset(); }

ReactorKinetics::ReactorKinetics(const ReactorParameters& p) : params_(p) { reset(); }

double ReactorKinetics::rodWorthFraction(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x - std::sin(2.0 * kPi * x) / (2.0 * kPi);
}

double ReactorKinetics::rodReactivity(double insertion) const {
    return params_.excessReactivity - params_.totalRodWorth * rodWorthFraction(insertion);
}

double ReactorKinetics::equilibriumPower(double insertion) const {
    const double rho = rodReactivity(insertion);
    const double span = -params_.temperatureCoefficient * params_.fullPowerTemperatureRise;
    return std::max(0.0, rho / span);
}

void ReactorKinetics::reset(double rodInsertion) {
    state_ = ReactorState{};
    state_.rodInsertion = std::clamp(rodInsertion, 0.0, 1.0);
    state_.rodTarget = state_.rodInsertion;
    state_.power = equilibriumPower(state_.rodInsertion);
    state_.temperatureRise = params_.fullPowerTemperatureRise * state_.power;
    for (int i = 0; i < 6; ++i) precursors_[i] = kBeta[i] * state_.power / (params_.neutronLifetime * kLambda[i]);
    previousPower_ = state_.power;
    previousTime_ = 0.0;
    updateDerived();
}

void ReactorKinetics::setRodTarget(double insertion) {
    if (state_.tripped) return;
    state_.rodTarget = std::clamp(insertion, 0.0, 1.0);
}

void ReactorKinetics::scram() {
    state_.tripped = true;
    state_.rodTarget = 1.0;
}

void ReactorKinetics::resetTrip() {
    state_.tripped = false;
    state_.overpowerTrip = false;
    state_.rodTarget = state_.rodInsertion;
}

void ReactorKinetics::updateDerived() {
    const double rho = rodReactivity(state_.rodInsertion) + params_.temperatureCoefficient * state_.temperatureRise;
    state_.reactivity = rho;
    state_.keff = 1.0 / (1.0 - rho);
}

void ReactorKinetics::advanceModel(double dt) {
    const double rho = state_.reactivity;
    double sumBetaA = 0.0;
    double sumLambdaAC = 0.0;
    std::array<double, 6> a{};
    for (int i = 0; i < 6; ++i) {
        a[i] = std::exp(-kLambda[i] * dt);
        sumBetaA += kBeta[i] * a[i];
        sumLambdaAC += kLambda[i] * a[i] * precursors_[i];
    }
    const double denominator = std::max(sumBetaA - rho, 1.0e-6);
    const double n = (params_.neutronLifetime * sumLambdaAC + params_.sourceTerm) / denominator;
    for (int i = 0; i < 6; ++i) {
        const double b = kBeta[i] * (1.0 - a[i]) / (params_.neutronLifetime * kLambda[i]);
        precursors_[i] = a[i] * precursors_[i] + b * n;
    }
    state_.power = n;
    const double target = params_.fullPowerTemperatureRise * n;
    const double k = 1.0 - std::exp(-dt / params_.thermalTimeConstant);
    state_.temperatureRise += (target - state_.temperatureRise) * k;
}

void ReactorKinetics::step(double seconds) {
    if (seconds <= 0.0) return;
    const double speed = state_.tripped ? params_.scramSpeed : params_.rodSpeed;
    const double maxMove = speed * seconds;
    const double delta = state_.rodTarget - state_.rodInsertion;
    state_.rodInsertion += std::clamp(delta, -maxMove, maxMove);
    state_.rodInsertion = std::clamp(state_.rodInsertion, 0.0, 1.0);

    const double modelTime = seconds * params_.timeScale;
    const int substeps = std::max(1, static_cast<int>(std::ceil(modelTime / 0.05)));
    const double dt = modelTime / substeps;
    for (int i = 0; i < substeps; ++i) {
        updateDerived();
        advanceModel(dt);
    }
    updateDerived();
    state_.time += modelTime;

    if (!state_.tripped && state_.power >= params_.overpowerTrip) {
        scram();
        state_.overpowerTrip = true;
    }

    const double dtEval = state_.time - previousTime_;
    if (dtEval > 0.25) {
        const double dn = state_.power - previousPower_;
        const double rate = dn / dtEval;
        if (std::fabs(rate) > 1.0e-9 && state_.power > 1.0e-9) {
            double period = state_.power / rate;
            if (std::fabs(period) > 9999.0) period = 0.0;
            state_.period = period;
        } else {
            state_.period = 0.0;
        }
        previousPower_ = state_.power;
        previousTime_ = state_.time;
    }
}

}
