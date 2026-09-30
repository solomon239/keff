#pragma once

#include <array>

namespace keff {

struct ReactorParameters {
    double ratedPowerMW = 250.0;
    double neutronLifetime = 2.0e-5;
    double sourceTerm = 3.0e-8;
    double excessReactivity = 0.0054;
    double totalRodWorth = 0.020;
    double temperatureCoefficient = -4.2e-5;
    double fullPowerTemperatureRise = 120.0;
    double thermalTimeConstant = 8.0;
    double timeScale = 3.0;
    double rodSpeed = 0.10;
    double scramSpeed = 0.65;
    double overpowerTrip = 1.20;
};

struct ReactorState {
    double power = 0.0;
    double temperatureRise = 0.0;
    double rodInsertion = 1.0;
    double rodTarget = 1.0;
    double reactivity = 0.0;
    double keff = 1.0;
    double period = 0.0;
    double time = 0.0;
    bool tripped = false;
    bool overpowerTrip = false;
};

class ReactorKinetics {
public:
    ReactorKinetics();
    explicit ReactorKinetics(const ReactorParameters& p);

    void reset(double rodInsertion = 0.30);
    void setRodTarget(double insertion);
    void scram();
    void resetTrip();
    void step(double seconds);

    const ReactorState& state() const { return state_; }
    const ReactorParameters& parameters() const { return params_; }

    static double rodWorthFraction(double insertion);
    double rodReactivity(double insertion) const;
    double equilibriumPower(double insertion) const;

private:
    void updateDerived();
    void advanceModel(double dt);

    ReactorParameters params_;
    ReactorState state_;
    std::array<double, 6> precursors_{};
    double previousPower_ = 0.0;
    double previousTime_ = 0.0;
};

}
