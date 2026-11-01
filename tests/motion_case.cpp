#include <QCoreApplication>
#include <cstdio>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 11) {
        std::printf("usage: motion_case DATA_DIR PARTICLES BATCHES INACTIVE SEED STEPS START_X DELTA_X T_END MOVING(0|1)\n");
        return 2;
    }
    if (!NuclearLibrary::instance().load(QString::fromUtf8(argv[1]))) {
        std::printf("library failed to load\n");
        return 1;
    }
    Project p;
    p.title = "TIMEDEP motion case";
    p.mode = SimMode::Eigenvalue;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = QString::fromUtf8(argv[2]).toLongLong();
    p.settings.batches = QString::fromUtf8(argv[3]).toInt();
    p.settings.inactiveBatches = QString::fromUtf8(argv[4]).toInt();
    p.settings.seed = QString::fromUtf8(argv[5]).toInt();
    p.settings.timeSteps = QString::fromUtf8(argv[6]).toInt();
    const double startX = QString::fromUtf8(argv[7]).toDouble();
    const double deltaX = QString::fromUtf8(argv[8]).toDouble();
    const double tEnd = QString::fromUtf8(argv[9]).toDouble();
    const bool moving = QString::fromUtf8(argv[10]).toInt() != 0;
    p.settings.startTime = 0.0;
    p.settings.endTime = tEnd;

    Body fuel;
    fuel.id = p.newId();
    fuel.kind = BodyKind::Primitive;
    fuel.primitive = PrimitiveKind::Sphere;
    fuel.params = {8.741, 0, 0, 0};
    fuel.transform.position = {0.0, 0.0, -8.741};
    fuel.material.percentMode = PercentMode::Atom;
    fuel.material.densityUnit = DensityUnit::AtomPerBarnCm;
    fuel.material.components = {{"U235", 0.04479}, {"U238", 0.002498}, {"U234", 0.000463}};
    fuel.material.density = 0.04479 + 0.002498 + 0.000463;
    fuel.name = "Fuel";
    p.bodies.push_back(fuel);

    Body slab;
    slab.id = p.newId();
    slab.kind = BodyKind::Primitive;
    slab.primitive = PrimitiveKind::Cuboid;
    slab.params = {12.0, 60.0, 60.0, 0};
    slab.transform.position = {startX, 0.0, -30.0};
    slab.material.percentMode = PercentMode::Atom;
    slab.material.densityUnit = DensityUnit::AtomPerBarnCm;
    slab.material.components = {{"U238", 0.0478}};
    slab.material.density = 0.0478;
    slab.name = "Reflector";
    if (moving) {
        Motion m;
        m.kind = MotionKind::Translate;
        m.delta = {deltaX, 0.0, 0.0};
        m.startTime = 0.0;
        m.endTime = tEnd;
        slab.motions.append(m);
    }
    p.bodies.push_back(slab);

    TallyDef t;
    t.name = "Flux";
    t.score = "flux";
    t.particles = {"Neutron"};
    t.resolution = 12;
    p.tallies.append(t);

    QString error;
    QStringList warnings;
    auto model = TransportModel::build(p, TransportOptions{}, &error, &warnings, nullptr);
    if (!model) {
        std::printf("build failed: %s\n", error.toUtf8().constData());
        return 1;
    }
    RunCallbacks cb;
    const SimulationResults r = runSimulation(p, *model, cb);
    if (!r.ok) {
        std::printf("run failed: %s\n", r.error.toUtf8().constData());
        return 1;
    }
    if (r.kSteps.empty()) std::printf("kstep 0 0 %.6f %.6f\n", r.kCombined.mean, r.kCombined.stdev);
    for (std::size_t i = 0; i < r.kSteps.size(); ++i)
        std::printf("kstep %zu %.9g %.6f %.6f\n", i, r.kSteps[i].time, r.kSteps[i].kCombined.mean, r.kSteps[i].kCombined.stdev);
    std::printf("seconds %.1f\n", r.seconds);
    return 0;
}
