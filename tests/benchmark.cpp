#include <QCoreApplication>
#include <QDir>
#include <cstdio>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

Material weightMaterial(std::initializer_list<MaterialComponent> parts, double density) {
    Material m;
    m.percentMode = PercentMode::Weight;
    m.components = QVector<MaterialComponent>(parts);
    m.density = density;
    return m;
}

Material atomMaterial(std::initializer_list<MaterialComponent> parts, double atomDensity) {
    Material m;
    m.percentMode = PercentMode::Atom;
    m.components = QVector<MaterialComponent>(parts);
    m.density = atomDensity;
    m.densityUnit = DensityUnit::AtomPerBarnCm;
    return m;
}

Project sphereProject(const QString& title, double radius, const Material& material, long long particles, int batches, int inactive) {
    Project p;
    p.title = title;
    p.mode = SimMode::Eigenvalue;
    p.background = weightMaterial({{"H1", 100.0}}, 1e-12);
    p.settings.particlesPerBatch = particles;
    p.settings.batches = batches;
    p.settings.inactiveBatches = inactive;
    TallyDef flux;
    flux.resolution = 8;
    p.tallies.append(flux);
    Body b;
    b.id = p.newId();
    b.kind = BodyKind::Primitive;
    b.primitive = PrimitiveKind::Sphere;
    b.params = {radius, 0, 0, 0};
    b.transform.position = {0, 0, -radius};
    b.material = material;
    b.name = QStringLiteral("Sphere");
    p.bodies.push_back(b);
    return p;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString library = argv[1];
    const QString which = argv[2];
    const long long particles = argc > 3 ? QString(argv[3]).toLongLong() : 5000;
    const int batches = argc > 4 ? QString(argv[4]).toInt() : 60;
    const int inactive = argc > 5 ? QString(argv[5]).toInt() : 15;

    NuclearLibrary& lib = NuclearLibrary::instance();
    if (!lib.load(library)) {
        std::printf("library failed: %s\n", lib.status().message.toUtf8().constData());
        return 2;
    }
    Project project;
    double expected = 1.0;
    if (which == "godiva") {
        project = sphereProject("Godiva", 8.7407, weightMaterial({{"U234", 1.02}, {"U235", 93.71}, {"U238", 5.27}}, 18.74), particles, batches, inactive);
    } else {
        project = sphereProject("Jezebel", 6.385,
                                atomMaterial({{"Pu239", 3.7047e-2}, {"Pu240", 1.7512e-3}, {"Pu241", 1.1674e-4}, {"Ga", 1.3752e-3}}, 4.0290e-2), particles, batches, inactive);
    }
    QString error;
    QStringList warnings;
    auto model = TransportModel::build(project, TransportOptions{}, &error, &warnings, nullptr);
    if (!model) {
        std::printf("build failed: %s\n", error.toUtf8().constData());
        return 3;
    }
    RunCallbacks cb;
    cb.onBatch = [&](int b, int total, const BatchRecord& r, double t) {
        if (b % 10 == 0 || b == total)
            std::printf("batch %3d/%d  k_col=%.5f k_abs=%.5f k_trk=%.5f  running=%.5f +- %.5f  H=%.3f  %.1fs\n", b, total, r.kCollision, r.kAbsorption,
                        r.kTracklength, r.kRunning, r.kRunningStdev, r.entropy, t);
    };
    const SimulationResults res = runSimulation(project, *model, cb);
    if (!res.error.isEmpty()) {
        std::printf("run failed: %s\n", res.error.toUtf8().constData());
        return 4;
    }
    std::printf("\n%s  threads=%d  time %.1f s  lost=%lld\n", which.toUtf8().constData(), res.threads, res.seconds, res.lostParticles);
    std::printf("k (collision)   = %.5f +- %.5f\n", res.kCollision.mean, res.kCollision.stdev);
    std::printf("k (absorption)  = %.5f +- %.5f\n", res.kAbsorption.mean, res.kAbsorption.stdev);
    std::printf("k (track-length)= %.5f +- %.5f\n", res.kTracklength.mean, res.kTracklength.stdev);
    std::printf("k (combined)    = %.5f +- %.5f   (benchmark %.4f, difference %+.0f pcm)\n", res.kCombined.mean, res.kCombined.stdev, expected,
                (res.kCombined.mean - expected) * 1e5);
    std::printf("leakage fraction = %.4f\n", res.leakage.mean);
    return 0;
}
