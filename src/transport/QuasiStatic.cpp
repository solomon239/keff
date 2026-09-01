#include "transport/QuasiStatic.h"

#include <algorithm>
#include <utility>

namespace keff::transport {

namespace {

struct StepGeometry {
    TransportModel& model;
    std::vector<TransportCell> saved;
    Aabb fissionBox;
    int motionSteps;
    std::vector<std::vector<TransportCell>> stepCells;

    explicit StepGeometry(TransportModel& m) : model(m), fissionBox(m.fissionBox), motionSteps(m.motionSteps) {
        saved = std::move(model.cells);
        stepCells = std::move(model.stepCells);
        model.stepCells.clear();
        model.motionSteps = 0;
    }

    void select(int step) {
        model.cells = step == 0 ? std::move(saved) : std::move(stepCells[static_cast<std::size_t>(step)]);
        model.fissionBox = Aabb{};
        for (const TransportCell& c : model.cells)
            if (model.materials[static_cast<std::size_t>(c.material)].fissionable) model.fissionBox.merge(c.box);
    }

    void release(int step) {
        if (step == 0) saved = std::move(model.cells);
        else stepCells[static_cast<std::size_t>(step)] = std::move(model.cells);
        model.cells.clear();
    }

    ~StepGeometry() {
        model.cells = std::move(saved);
        model.stepCells = std::move(stepCells);
        model.motionSteps = motionSteps;
        model.fissionBox = fissionBox;
    }
};

}

SimulationResults runQuasiStatic(const Project& project, TransportModel& model, const RunCallbacks& callbacks) {
    SimulationResults total;
    total.mode = project.mode;
    total.title = project.title;
    total.particlesPerBatch = project.settings.particlesPerBatch;
    total.batches = project.settings.batches;
    total.inactive = project.settings.inactiveBatches;

    const int steps = model.motionSteps;
    const double start = model.motionStart;
    const double width = model.motionWidth;
    const int perStep = project.settings.batches;

    StepGeometry geometry(model);
    std::vector<SimulationResults> parts;
    parts.reserve(static_cast<std::size_t>(steps));
    double elapsedBefore = 0.0;

    for (int step = 0; step < steps; ++step) {
        geometry.select(step);
        RunCallbacks inner;
        inner.cancelled = callbacks.cancelled;
        if (callbacks.onBatch) {
            const double before = elapsedBefore;
            inner.onBatch = [&, step, before](int batch, int, const BatchRecord& record, double elapsed) {
                callbacks.onBatch(step * perStep + batch, steps * perStep, record, before + elapsed);
            };
        }
        SimulationResults part = runSimulation(project, model, inner);
        geometry.release(step);
        elapsedBefore += part.seconds;
        if (!part.error.isEmpty()) {
            total.error = QStringLiteral("Time step %1 of %2: %3").arg(step + 1).arg(steps).arg(part.error);
            total.seconds = elapsedBefore;
            return total;
        }
        const bool cancelled = part.cancelled;
        parts.push_back(std::move(part));
        if (cancelled) {
            total.cancelled = true;
            break;
        }
    }

    const int done = static_cast<int>(parts.size());
    total.seconds = elapsedBefore;
    total.threads = parts.empty() ? 1 : parts.front().threads;
    for (const SimulationResults& part : parts) {
        total.lostParticles += part.lostParticles;
        total.totalHistories += part.totalHistories;
        total.sourceIntensity = part.sourceIntensity;
    }
    if (parts.empty()) return total;

    for (int step = 0; step < done; ++step) {
        const SimulationResults& part = parts[static_cast<std::size_t>(step)];
        StepEstimate e;
        e.timeLo = start + step * width;
        e.timeHi = e.timeLo + width;
        e.time = 0.5 * (e.timeLo + e.timeHi);
        e.kCollision = part.kCollision;
        e.kAbsorption = part.kAbsorption;
        e.kTracklength = part.kTracklength;
        e.kCombined = part.kCombined;
        e.leakage = part.leakage;
        total.kSteps.push_back(e);
    }

    const SimulationResults& first = parts.front();
    total.history = first.history;
    total.kCollision = first.kCollision;
    total.kAbsorption = first.kAbsorption;
    total.kTracklength = first.kTracklength;
    total.kCombined = first.kCombined;
    total.leakage = first.leakage;
    total.leakageEnergy = first.leakageEnergy;
    total.depositedEnergy = first.depositedEnergy;
    total.warnings = first.warnings;

    if (done == steps) {
        for (std::size_t t = 0; t < first.tallies.size(); ++t) {
            TallyResult merged = first.tallies[t];
            merged.nt = steps;
            merged.timeLo = start;
            merged.timeHi = start + steps * width;
            for (int step = 1; step < steps; ++step) {
                const TallyResult& other = parts[static_cast<std::size_t>(step)].tallies[t];
                merged.mean.insert(merged.mean.end(), other.mean.begin(), other.mean.end());
                merged.stdev.insert(merged.stdev.end(), other.stdev.begin(), other.stdev.end());
            }
            total.tallies.push_back(std::move(merged));
        }
        for (std::size_t c = 0; c < first.covariances.size(); ++c) {
            TallyCovariance merged = first.covariances[c];
            for (int step = 1; step < steps; ++step) {
                const TallyCovariance& other = parts[static_cast<std::size_t>(step)].covariances[c];
                merged.value.insert(merged.value.end(), other.value.begin(), other.value.end());
            }
            total.covariances.push_back(std::move(merged));
        }
    }
    total.ok = !total.cancelled && done == steps;
    return total;
}

}
