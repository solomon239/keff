#include <QCoreApplication>
#include <QStringList>
#include <cmath>
#include <cstdio>
#include <vector>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 8) {
        std::printf("usage: photon_case DATA_DIR COMPOSITION DENSITY HALF_WIDTH ENERGY_EV PARTICLES RUNS\n");
        return 2;
    }
    NuclearLibrary& lib = NuclearLibrary::instance();
    if (!lib.load(QString::fromUtf8(argv[1]))) {
        std::printf("library failed to load\n");
        return 1;
    }
    Material material;
    for (const QString& part : QString::fromUtf8(argv[2]).split(',', Qt::SkipEmptyParts)) {
        const QStringList kv = part.split(':');
        material.components.push_back({kv[0], kv[1].toDouble()});
    }
    material.density = QString::fromUtf8(argv[3]).toDouble();
    const double radius = QString::fromUtf8(argv[4]).toDouble();
    const double energy = QString::fromUtf8(argv[5]).toDouble();
    const long long particles = QString::fromUtf8(argv[6]).toLongLong();
    const int runs = QString::fromUtf8(argv[7]).toInt();
    const bool brems = argc > 8 && QString::fromUtf8(argv[8]) == QStringLiteral("ttb");

    const double edges[5] = {1000.0, 0.1 * energy, 0.5 * energy, 0.9 * energy, 1.0001 * energy};
    std::vector<std::vector<double>> groups(4);
    std::vector<double> leaks, deposits, leakEnergies, balances;
    for (int run = 0; run < runs; ++run) {
        Project p;
        p.title = "Photon case";
        p.mode = SimMode::SteadyState;
        p.background = Material{};
        p.background.components = {{"H1", 100.0}};
        p.background.density = 1e-12;
        p.settings.particlesPerBatch = particles;
        p.settings.batches = 1;
        p.settings.inactiveBatches = 0;
        p.settings.seed = 1000 + run * 17;
        p.settings.bremsstrahlung = brems;
        for (int g = 0; g < 4; ++g) {
            TallyDef t;
            t.name = QStringLiteral("g%1").arg(g);
            t.score = "flux";
            t.particles = QStringList{QStringLiteral("Photon")};
            t.energyMinEv = edges[g];
            t.energyMaxEv = edges[g + 1];
            t.resolution = 8;
            p.tallies.append(t);
        }
        TallyDef heat;
        heat.name = "heat";
        heat.score = "heating";
        heat.particles = QStringList{QStringLiteral("Photon")};
        heat.resolution = 8;
        p.tallies.append(heat);
        Body sphere;
        sphere.id = p.newId();
        sphere.kind = BodyKind::Primitive;
        sphere.primitive = PrimitiveKind::Cuboid;
        sphere.params = {2.0 * radius, 2.0 * radius, 2.0 * radius, 0};
        sphere.transform.position = {0, 0, -radius};
        sphere.material = material;
        sphere.name = "Cube";
        p.bodies.push_back(sphere);
        Body src;
        src.id = p.newId();
        src.kind = BodyKind::PointSource;
        src.name = "Source";
        src.source.enabled = true;
        src.source.particle = ParticleType::Photon;
        src.source.spectrum = SpectrumType::Monoenergetic;
        src.source.energyMeV = energy * 1e-6;
        src.source.intensity = 1.0;
        p.bodies.push_back(src);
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
        leaks.push_back(res.leakage.mean);
        leakEnergies.push_back(res.leakageEnergy.mean);
        {
            const TallyResult& r = res.tallies[4];
            const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
            double sum = 0.0;
            for (double m : r.mean) sum += m * voxel;
            deposits.push_back(sum);
            balances.push_back((sum + res.leakageEnergy.mean) / energy - 1.0);
        }
        for (int g = 0; g < 4; ++g) {
            const TallyResult& r = res.tallies[static_cast<std::size_t>(g)];
            const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
            double sum = 0.0;
            for (double m : r.mean) sum += m * voxel;
            groups[static_cast<std::size_t>(g)].push_back(sum);
        }
    }
    auto report = [&](const char* name, const std::vector<double>& v) {
        double m = 0.0;
        for (double x : v) m += x;
        m /= static_cast<double>(v.size());
        double s = 0.0;
        for (double x : v) s += (x - m) * (x - m);
        const double err = v.size() > 1 ? std::sqrt(s / static_cast<double>(v.size() - 1) / static_cast<double>(v.size())) : 0.0;
        std::printf("%s %.8g %.3g\n", name, m, err);
    };
    report("leakage", leaks);
    report("deposit", deposits);
    report("leakenergy", leakEnergies);
    report("balance", balances);
    for (int g = 0; g < 4; ++g) report(g == 0 ? "group0" : g == 1 ? "group1" : g == 2 ? "group2" : "group3", groups[static_cast<std::size_t>(g)]);
    return 0;
}
