#include <QCoreApplication>
#include <QStringList>
#include <cstdio>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 10) {
        std::printf("usage: keff_case DATA_DIR COMPOSITION ATOM_DENSITY RADIUS THERMAL_TABLE|none PARTICLES BATCHES INACTIVE SEED\n");
        return 2;
    }
    NuclearLibrary& lib = NuclearLibrary::instance();
    if (!lib.load(QString::fromUtf8(argv[1]))) {
        std::printf("library failed to load\n");
        return 1;
    }
    Material material;
    material.percentMode = PercentMode::Atom;
    material.densityUnit = DensityUnit::AtomPerBarnCm;
    for (const QString& part : QString::fromUtf8(argv[2]).split(',', Qt::SkipEmptyParts)) {
        const QStringList kv = part.split(':');
        material.components.push_back({kv[0], kv[1].toDouble()});
    }
    material.density = QString::fromUtf8(argv[3]).toDouble();
    const double radius = QString::fromUtf8(argv[4]).toDouble();
    const QString table = QString::fromUtf8(argv[5]);
    if (table != QStringLiteral("none")) material.thermal = {{QStringLiteral("H1"), table}};

    Project p;
    p.title = "k case";
    p.mode = SimMode::Eigenvalue;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = QString::fromUtf8(argv[6]).toLongLong();
    p.settings.batches = QString::fromUtf8(argv[7]).toInt();
    p.settings.inactiveBatches = QString::fromUtf8(argv[8]).toInt();
    p.settings.seed = QString::fromUtf8(argv[9]).toInt();
    const bool cube = argc > 10 && QString::fromUtf8(argv[10]) == QStringLiteral("cube");
    Body sphere;
    sphere.id = p.newId();
    sphere.kind = BodyKind::Primitive;
    sphere.primitive = cube ? PrimitiveKind::Cuboid : PrimitiveKind::Sphere;
    if (cube) sphere.params = {2.0 * radius, 2.0 * radius, 2.0 * radius, 0};
    else sphere.params = {radius, 0, 0, 0};
    sphere.transform.position = {0, 0, -radius};
    sphere.material = material;
    sphere.name = "Sphere";
    p.bodies.push_back(sphere);

    QString error;
    QStringList warnings;
    auto model = TransportModel::build(p, TransportOptions{}, &error, &warnings, nullptr);
    if (!model) {
        std::printf("model error: %s\n", error.toUtf8().constData());
        return 1;
    }
    RunCallbacks cb;
    const SimulationResults res = runSimulation(p, *model, cb);
    if (!res.ok) {
        std::printf("run error: %s\n", res.error.toUtf8().constData());
        return 1;
    }
    std::printf("kcombined %.6f %.6f\n", res.kCombined.mean, res.kCombined.stdev);
    std::printf("kcollision %.6f %.6f\n", res.kCollision.mean, res.kCollision.stdev);
    std::printf("kabsorption %.6f %.6f\n", res.kAbsorption.mean, res.kAbsorption.stdev);
    std::printf("ktracklength %.6f %.6f\n", res.kTracklength.mean, res.kTracklength.stdev);
    std::printf("leakage %.6f %.6f\n", res.leakage.mean, res.leakage.stdev);
    std::printf("seconds %.1f lost %lld\n", res.seconds, res.lostParticles);
    return 0;
}
