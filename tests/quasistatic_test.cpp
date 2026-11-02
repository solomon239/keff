#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-90s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

struct Case {
    double slabX = 30.0;
    bool moving = false;
    double delta = 0.0;
    int steps = 4;
    long long particles = 4000;
    int batches = 30;
    int inactive = 10;
    int seed = 11;
};

Project build(const Case& c) {
    Project p;
    p.title = "Quasi-static";
    p.mode = SimMode::Eigenvalue;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = c.particles;
    p.settings.batches = c.batches;
    p.settings.inactiveBatches = c.inactive;
    p.settings.startTime = 0.0;
    p.settings.endTime = 4.0;
    p.settings.timeSteps = c.steps;
    p.settings.seed = c.seed;
    Body sphere;
    sphere.id = p.newId();
    sphere.kind = BodyKind::Primitive;
    sphere.primitive = PrimitiveKind::Sphere;
    sphere.params = {8.741, 0, 0, 0};
    sphere.transform.position = {0.0, 0.0, -8.741};
    sphere.material.components = {{"U235", 93.71}, {"U238", 5.27}, {"U234", 1.02}};
    sphere.material.density = 18.74;
    sphere.name = "Fuel";
    p.bodies.push_back(sphere);
    Body slab;
    slab.id = p.newId();
    slab.kind = BodyKind::Primitive;
    slab.primitive = PrimitiveKind::Cuboid;
    slab.params = {12.0, 60.0, 60.0, 0};
    slab.transform.position = {c.slabX, 0.0, -30.0};
    slab.material.components = {{"U238", 100.0}};
    slab.material.density = 18.9;
    slab.name = "Reflector";
    if (c.moving) {
        Motion m;
        m.kind = MotionKind::Translate;
        m.delta = {c.delta, 0.0, 0.0};
        m.startTime = 0.0;
        m.endTime = 4.0;
        slab.motions.append(m);
    }
    p.bodies.push_back(slab);
    TallyDef t;
    t.name = "Flux";
    t.score = "flux";
    t.particles = {"Neutron"};
    t.resolution = 24;
    p.tallies.append(t);
    return p;
}

bool run(const Project& p, SimulationResults* out, QString* message) {
    QStringList warnings;
    auto model = TransportModel::build(p, TransportOptions{}, message, &warnings, nullptr);
    if (!model) return false;
    RunCallbacks cb;
    *out = runSimulation(p, *model, cb);
    if (!out->ok) *message = out->error;
    return out->ok;
}

double meshIntegral(const TallyResult& t, int step) {
    const std::size_t voxels = static_cast<std::size_t>(t.nx) * t.ny * t.nz;
    const std::size_t layer = voxels * static_cast<std::size_t>(t.slotCount());
    const std::size_t slot = static_cast<std::size_t>(t.ne > 1 ? t.ne : 0) * voxels;
    const double voxel = (t.hi.x - t.lo.x) / t.nx * (t.hi.y - t.lo.y) / t.ny * (t.hi.z - t.lo.z) / t.nz;
    double sum = 0.0;
    for (std::size_t i = 0; i < voxels; ++i) sum += t.mean[static_cast<std::size_t>(step) * layer + slot + i] * voxel;
    return sum;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QByteArray data = qgetenv("KEFF_TEST_DATA");
    if (data.isEmpty() || !NuclearLibrary::instance().load(QString::fromUtf8(data))) {
        std::printf("KEFF_TEST_DATA not set or not loadable: skipping quasi-static tests\n");
        return 0;
    }

    Case moving;
    moving.moving = true;
    moving.slabX = 30.0;
    moving.delta = -16.0;
    SimulationResults dynamic;
    QString message;
    const bool ran = run(build(moving), &dynamic, &message);
    check(ran, "quasi-static eigenvalue run completes");
    if (!ran) {
        std::printf("%s\n", message.toUtf8().constData());
        return 1;
    }
    check(dynamic.kSteps.size() == 4, "one k-effective per time step");
    check(dynamic.tallies.size() == 1 && dynamic.tallies[0].nt == 4, "tally carries one layer per time step");
    check(std::abs(dynamic.kSteps[0].time - 0.5) < 1e-12 && std::abs(dynamic.kSteps[3].timeHi - 4.0) < 1e-12, "step times follow the time range");

    const double offsets[4] = {-2.0, -6.0, -10.0, -14.0};
    double worstK = 0.0;
    double worstTally = 0.0;
    for (int s = 0; s < 4; ++s) {
        Case still;
        still.slabX = 30.0 + offsets[s];
        SimulationResults reference;
        if (!run(build(still), &reference, &message)) {
            check(false, "static reference run completes");
            std::printf("%s\n", message.toUtf8().constData());
            return 1;
        }
        const StepEstimate& e = dynamic.kSteps[static_cast<std::size_t>(s)];
        worstK = std::max({worstK, std::abs(e.kCombined.mean - reference.kCombined.mean), std::abs(e.kCollision.mean - reference.kCollision.mean),
                           std::abs(e.kAbsorption.mean - reference.kAbsorption.mean), std::abs(e.kTracklength.mean - reference.kTracklength.mean)});
        const double a = meshIntegral(dynamic.tallies[0], s);
        const double b = meshIntegral(reference.tallies[0], 0);
        worstTally = std::max(worstTally, std::abs(a - b) / std::max(std::abs(b), 1e-300));
        std::printf("step %d slab at x = %.1f: k = %.5f +- %.5f (static %.5f)\n", s, still.slabX, e.kCombined.mean, e.kCombined.stdev, reference.kCombined.mean);
    }
    std::printf("largest k difference to static runs: %.3e, largest relative flux-integral difference: %.3e\n", worstK, worstTally);
    check(worstK == 0.0, "k-effective of each step equals the static run at the same pose exactly");
    check(worstTally < 0.1, "flux integral of each step agrees with the static run (meshes differ: union of poses against one pose)");

    bool monotone = true;
    for (int s = 1; s < 4; ++s) monotone = monotone && dynamic.kSteps[static_cast<std::size_t>(s)].kCombined.mean > dynamic.kSteps[static_cast<std::size_t>(s - 1)].kCombined.mean;
    check(monotone, "k-effective rises as the reflector approaches");

    Case rerun = moving;
    SimulationResults again;
    run(build(rerun), &again, &message);
    bool same = again.kSteps.size() == dynamic.kSteps.size();
    for (std::size_t s = 0; same && s < again.kSteps.size(); ++s) same = again.kSteps[s].kCombined.mean == dynamic.kSteps[s].kCombined.mean;
    check(same, "repeating the run reproduces every step exactly");

    Case frozen = moving;
    frozen.delta = 0.0;
    SimulationResults flat;
    run(build(frozen), &flat, &message);
    Case stillFar;
    SimulationResults base;
    run(build(stillFar), &base, &message);
    bool equal = flat.kSteps.size() == 4;
    for (std::size_t s = 0; equal && s < flat.kSteps.size(); ++s) equal = flat.kSteps[s].kCombined.mean == base.kCombined.mean;
    check(equal, "a zero displacement gives the static k-effective in every step");

    std::printf(failures == 0 ? "TIMEDEP QUASI-STATIC PASSED\n" : "TIMEDEP QUASI-STATIC FAILED\n");
    return failures == 0 ? 0 : 1;
}
