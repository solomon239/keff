#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app/SimulationRunner.h"
#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-88s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

constexpr double kC = 2.99792458e10;

struct Setup {
    double half = 3.0;
    Vec3 position{10.0, 0.0, 0.0};
    bool motion = false;
    Vec3 delta{0.0, 0.0, 0.0};
    double switchTime = 0.0;
    double tEnd = 4.0e-6;
    int steps = 4;
    double pulseStart = 0.0;
    double pulseStop = 1e-15;
    double density = 11.34;
    const char* isotope = "Pb208";
};

Project build(const Setup& s) {
    Project p;
    p.title = "Motion";
    p.mode = SimMode::Transient;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = 20000;
    p.settings.batches = 3;
    p.settings.inactiveBatches = 0;
    p.settings.startTime = 0.0;
    p.settings.endTime = s.tEnd;
    p.settings.timeSteps = s.steps;
    p.settings.seed = 77;
    p.settings.bremsstrahlung = true;
    Body cube;
    cube.id = p.newId();
    cube.kind = BodyKind::Primitive;
    cube.primitive = PrimitiveKind::Cuboid;
    cube.params = {2.0 * s.half, 2.0 * s.half, 2.0 * s.half, 0};
    cube.transform.position = {s.position.x, s.position.y, s.position.z - s.half};
    cube.material.components = {{QString::fromUtf8(s.isotope), 100.0}};
    cube.material.density = s.density;
    cube.name = "Block";
    if (s.motion) {
        Motion m;
        m.kind = MotionKind::Translate;
        m.delta = s.delta;
        m.startTime = s.switchTime;
        m.endTime = s.switchTime;
        cube.motions.append(m);
    }
    p.bodies.push_back(cube);
    Body src;
    src.id = p.newId();
    src.kind = BodyKind::PointSource;
    src.name = "Pulse";
    src.source.enabled = true;
    src.source.particle = ParticleType::Photon;
    src.source.spectrum = SpectrumType::Monoenergetic;
    src.source.energyMeV = 0.5;
    src.source.intensity = 1.0;
    src.source.timed = true;
    src.source.startTime = s.pulseStart;
    src.source.stopTime = s.pulseStop;
    p.bodies.push_back(src);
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

double relativeDifference(double a, double b) { return std::abs(a - b) / std::max({std::abs(a), std::abs(b), 1e-300}); }

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QByteArray data = qgetenv("KEFF_TEST_DATA");
    if (data.isEmpty() || !NuclearLibrary::instance().load(QString::fromUtf8(data))) {
        std::printf("KEFF_TEST_DATA not set or not loadable: skipping motion tests\n");
        return 0;
    }

    {
        Setup s;
        s.motion = true;
        s.steps = 40;
        s.density = 1e-9;
        s.half = 5.0;
        s.position = {0.0, 0.0, 0.0};
        const double firstFace = s.half / kC;
        s.tEnd = 0.8 * firstFace;
        s.pulseStop = 1e-3 * firstFace;
        s.switchTime = 1.0;
        Project p = build(s);
        p.tallies.clear();
        TallyDef t;
        t.name = "flux";
        t.score = "flux";
        t.particles = QStringList{QStringLiteral("Photon")};
        t.resolution = 8;
        p.tallies.append(t);
        SimulationResults res;
        QString message;
        bool ok = run(p, &res, &message);
        double worst = 1.0;
        if (ok) {
            const TallyResult& r = res.tallies[0];
            const std::size_t layer = static_cast<std::size_t>(r.nx) * static_cast<std::size_t>(r.ny) * static_cast<std::size_t>(r.nz);
            const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
            const double binWidth = s.tEnd / s.steps;
            worst = 0.0;
            for (int k = 0; k < s.steps; ++k) {
                double sum = 0.0;
                for (std::size_t i = 0; i < layer; ++i) sum += r.mean[static_cast<std::size_t>(k) * layer + i] * voxel;
                const double expected = kC * (k == 0 ? binWidth - 0.5 * s.pulseStop : binWidth);
                worst = std::max(worst, std::abs(sum / expected - 1.0));
            }
        }
        std::printf("   40 time-step edges crossed in flight: largest deviation from c times the time in the bin = %.2e\n", worst);
        check(ok && res.lostParticles == 0 && worst < 3e-4, "photons crossing many time-step edges keep an exact time of flight (moving geometry, zero displacement)");
    }

    {
        Setup still;
        Setup zero = still;
        zero.motion = true;
        zero.switchTime = 2.0e-6;
        SimulationResults a, b;
        QString message;
        const bool ok = run(build(still), &a, &message) && run(build(zero), &b, &message);
        const auto close = [](double x, double y) { return std::abs(x - y) <= 1e-9 * std::max(std::abs(x), std::abs(y)); };
        const bool same = ok && close(a.depositedEnergy.mean, b.depositedEnergy.mean) && close(a.leakageEnergy.mean, b.leakageEnergy.mean) && close(a.leakage.mean, b.leakage.mean);
        std::printf("   static deposit %.6f, zero-motion deposit %.6f, leakage %.6f %.6f\n", a.depositedEnergy.mean, b.depositedEnergy.mean, a.leakage.mean, b.leakage.mean);
        check(same, "a zero-displacement motion reproduces the static run exactly when no particle crosses a step edge");
    }

    {
        Setup base;
        base.position = {10.0, 0.0, 0.0};
        Setup moved = base;
        moved.position = {4.5, 0.0, 0.0};
        Setup early = base;
        early.motion = true;
        early.delta = {-5.5, 0.0, 0.0};
        early.switchTime = 2.0e-6;
        early.pulseStart = 0.5e-6;
        early.pulseStop = 0.5e-6 + 1e-15;
        Setup late = early;
        late.pulseStart = 3.0e-6;
        late.pulseStop = 3.0e-6 + 1e-15;
        Setup baseEarly = base;
        baseEarly.pulseStart = early.pulseStart;
        baseEarly.pulseStop = early.pulseStop;
        Setup movedLate = moved;
        movedLate.pulseStart = late.pulseStart;
        movedLate.pulseStop = late.pulseStop;
        SimulationResults rEarly, rLate, rBase, rMoved;
        QString message;
        const bool ok = run(build(early), &rEarly, &message) && run(build(late), &rLate, &message) && run(build(baseEarly), &rBase, &message) && run(build(movedLate), &rMoved, &message);
        std::printf("   deposit: moving-early %.6f, static-initial %.6f, moving-late %.6f, static-final %.6f\n", rEarly.depositedEnergy.mean, rBase.depositedEnergy.mean,
                    rLate.depositedEnergy.mean, rMoved.depositedEnergy.mean);
        check(ok && relativeDifference(rBase.depositedEnergy.mean, rMoved.depositedEnergy.mean) > 0.05, "the block position matters: initial and final positions deposit clearly different energy");
        check(ok && relativeDifference(rEarly.depositedEnergy.mean, rBase.depositedEnergy.mean) < 1e-9 && relativeDifference(rEarly.leakage.mean, rBase.leakage.mean) < 1e-9,
              "a pulse before the block moves sees the initial geometry (equals the static run)");
        check(ok && relativeDifference(rLate.depositedEnergy.mean, rMoved.depositedEnergy.mean) < 1e-9 && relativeDifference(rLate.leakage.mean, rMoved.leakage.mean) < 1e-9,
              "a pulse after the block moves sees the moved geometry (equals the static run at the final position)");
    }

    {
        auto rotated = [&](bool moving, double pulseTime, double eulerZ) {
            Project p = build(Setup{});
            p.bodies[0].params = {4.0, 8.0, 6.0, 0};
            p.bodies[0].transform.position = {8.0, 0.0, 0.0};
            p.bodies[0].transform.euler = {0.0, 0.0, eulerZ};
            p.bodies[0].motions.clear();
            if (moving) {
                Motion m;
                m.kind = MotionKind::Rotate;
                m.axis = {0.0, 0.0, 1.0};
                m.pivot = {8.0, 0.0, 3.0};
                m.angle = 90.0;
                m.startTime = 2.0e-6;
                m.endTime = 2.0e-6;
                p.bodies[0].motions.append(m);
            }
            p.bodies[1].source.startTime = pulseTime;
            p.bodies[1].source.stopTime = pulseTime + 1e-15;
            return p;
        };
        SimulationResults a, b, c, d;
        QString message;
        const bool ok = run(rotated(true, 0.5e-6, 0.0), &a, &message) && run(rotated(false, 0.5e-6, 0.0), &b, &message) && run(rotated(true, 3.0e-6, 0.0), &c, &message) &&
                        run(rotated(false, 3.0e-6, 90.0), &d, &message);
        std::printf("   rotation: moving-early %.6f, static-initial %.6f, moving-late %.6f, static-rotated %.6f\n", a.depositedEnergy.mean, b.depositedEnergy.mean, c.depositedEnergy.mean,
                    d.depositedEnergy.mean);
        check(ok && relativeDifference(b.depositedEnergy.mean, d.depositedEnergy.mean) > 0.05, "rotating the asymmetric block changes the deposited energy clearly");
        check(ok && relativeDifference(a.depositedEnergy.mean, b.depositedEnergy.mean) < 1e-9, "a pulse before the rotation sees the initial orientation");
        check(ok && relativeDifference(c.depositedEnergy.mean, d.depositedEnergy.mean) < 1e-9 && relativeDifference(c.leakage.mean, d.leakage.mean) < 1e-9,
              "a pulse after the rotation equals a static block with the rotated orientation (pivot and sense agree)");
    }

    {
        Setup s;
        s.motion = true;
        s.delta = {-5.5, 0.0, 0.0};
        s.switchTime = 2.0e-6;
        Project p = build(s);
        check(SimulationRunner::unsupportedReason(p).isEmpty(), "a transient project with a motion is accepted by the run guard");
        p.mode = SimMode::Eigenvalue;
        check(!SimulationRunner::unsupportedReason(p).isEmpty(), "a motion in an eigenvalue project is refused with a message");
    }

    std::printf("MOTION %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures;
}
