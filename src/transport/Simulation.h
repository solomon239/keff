#pragma once

#include <QString>
#include <atomic>
#include <functional>
#include <vector>

#include "transport/TransportModel.h"

namespace keff::transport {

enum class ScoreKind { Flux, Total, Scatter, Absorption, Fission, NuFission, Capture, Heating, Dose, Reaction, Current };

struct BatchRecord {
    bool active = false;
    double kCollision = 0.0;
    double kAbsorption = 0.0;
    double kTracklength = 0.0;
    double kRunning = 0.0;
    double kRunningStdev = 0.0;
    double entropy = 0.0;
    double leakage = 0.0;
    double leakageEnergy = 0.0;
    double depositedEnergy = 0.0;
    double reactionEnergy = 0.0;
};

struct TallyResult {
    TallyDef def;
    ScoreKind score = ScoreKind::Flux;
    int nx = 1;
    int ny = 1;
    int nz = 1;
    Vec3 lo;
    Vec3 hi;
    int nt = 1;
    double timeLo = 0.0;
    double timeHi = 0.0;
    QString particle = QStringLiteral("Neutron");
    int ne = 1;
    std::vector<double> energyEdges;
    std::vector<double> mean;
    std::vector<double> stdev;
    QString units;
    int slotCount() const { return ne > 1 ? ne + 1 : 1; }
};

struct TallyCovariance {
    int a = 0;
    int b = 0;
    std::vector<double> value;
};

struct Estimate {
    double mean = 0.0;
    double stdev = 0.0;
};

struct StepEstimate {
    double time = 0.0;
    double timeLo = 0.0;
    double timeHi = 0.0;
    Estimate kCollision;
    Estimate kAbsorption;
    Estimate kTracklength;
    Estimate kCombined;
    Estimate leakage;
};

struct SimulationResults {
    bool ok = false;
    bool cancelled = false;
    QString error;
    QStringList warnings;
    SimMode mode = SimMode::Eigenvalue;
    QString title;
    long long particlesPerBatch = 0;
    int batches = 0;
    int inactive = 0;
    double seconds = 0.0;
    int threads = 1;
    std::vector<BatchRecord> history;
    Estimate kCollision;
    Estimate kAbsorption;
    Estimate kTracklength;
    Estimate kCombined;
    Estimate leakage;
    Estimate leakageEnergy;
    Estimate depositedEnergy;
    Estimate reactionEnergy;
    std::vector<TallyResult> tallies;
    std::vector<TallyCovariance> covariances;
    double sourceIntensity = 0.0;
    long long lostParticles = 0;
    long long totalHistories = 0;
    std::vector<StepEstimate> kSteps;
};

struct RunCallbacks {
    std::function<void(int batch, int total, const BatchRecord& record, double elapsedSeconds)> onBatch;
    std::function<bool()> cancelled;
};

SimulationResults runSimulation(const Project& project, TransportModel& model, const RunCallbacks& callbacks);

}
