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
    if (argc < 13) {
        std::printf("usage: time_case DATA COMPOSITION ATOM_DENSITY HALF_WIDTH THERMAL_TABLE|none ENERGY_EV PARTICLES RUNS T_END BINS PULSE_END SOURCE_PARTICLE\n");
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
    const double half = QString::fromUtf8(argv[4]).toDouble();
    const QString table = QString::fromUtf8(argv[5]);
    if (table != QStringLiteral("none")) material.thermal = {{QStringLiteral("H1"), table}};
    const double energy = QString::fromUtf8(argv[6]).toDouble();
    const long long particles = QString::fromUtf8(argv[7]).toLongLong();
    const int runs = QString::fromUtf8(argv[8]).toInt();
    const double tEnd = QString::fromUtf8(argv[9]).toDouble();
    const int bins = QString::fromUtf8(argv[10]).toInt();
    const double pulseEnd = QString::fromUtf8(argv[11]).toDouble();
    const bool photon = QString::fromUtf8(argv[12]) == QStringLiteral("photon");

    std::vector<std::vector<std::vector<double>>> values(2, std::vector<std::vector<double>>(static_cast<std::size_t>(bins)));
    for (int run = 0; run < runs; ++run) {
        Project p;
        p.title = "Pulse";
        p.mode = SimMode::Transient;
        p.background = Material{};
        p.background.components = {{"H1", 100.0}};
        p.background.density = 1e-12;
        p.settings.particlesPerBatch = particles;
        p.settings.batches = 1;
        p.settings.inactiveBatches = 0;
        p.settings.startTime = 0.0;
        p.settings.endTime = tEnd;
        p.settings.timeSteps = bins;
        p.settings.seed = 500 + run * 31;
        p.settings.bremsstrahlung = false;
        for (int g = 0; g < 2; ++g) {
            TallyDef t;
            t.name = g == 0 ? "all" : "thermal";
            t.score = "flux";
            t.particles = QStringList{photon ? QStringLiteral("Photon") : QStringLiteral("Neutron")};
            t.energyMinEv = 0.0;
            t.energyMaxEv = g == 0 ? 1e9 : 0.4;
            t.resolution = 6;
            p.tallies.append(t);
        }
        Body cube;
        cube.id = p.newId();
        cube.kind = BodyKind::Primitive;
        cube.primitive = PrimitiveKind::Cuboid;
        cube.params = {2.0 * half, 2.0 * half, 2.0 * half, 0};
        cube.transform.position = {0, 0, -half};
        cube.material = material;
        cube.name = "Cube";
        p.bodies.push_back(cube);
        Body src;
        src.id = p.newId();
        src.kind = BodyKind::PointSource;
        src.name = "Source";
        src.source.enabled = true;
        src.source.particle = photon ? ParticleType::Photon : ParticleType::Neutron;
        src.source.spectrum = SpectrumType::Monoenergetic;
        src.source.energyMeV = energy * 1e-6;
        src.source.intensity = 1.0;
        src.source.timed = true;
        src.source.startTime = 0.0;
        src.source.stopTime = pulseEnd;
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
        for (int g = 0; g < 2; ++g) {
            const TallyResult& r = res.tallies[static_cast<std::size_t>(g)];
            const std::size_t layer = static_cast<std::size_t>(r.nx) * static_cast<std::size_t>(r.ny) * static_cast<std::size_t>(r.nz);
            const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
            for (int k = 0; k < bins; ++k) {
                double sum = 0.0;
                for (std::size_t i = 0; i < layer; ++i) sum += r.mean[static_cast<std::size_t>(k) * layer + i] * voxel;
                values[static_cast<std::size_t>(g)][static_cast<std::size_t>(k)].push_back(sum);
            }
        }
    }
    for (int g = 0; g < 2; ++g)
        for (int k = 0; k < bins; ++k) {
            const std::vector<double>& v = values[static_cast<std::size_t>(g)][static_cast<std::size_t>(k)];
            double m = 0.0;
            for (double x : v) m += x;
            m /= static_cast<double>(v.size());
            double s = 0.0;
            for (double x : v) s += (x - m) * (x - m);
            const double err = v.size() > 1 ? std::sqrt(s / static_cast<double>(v.size() - 1) / static_cast<double>(v.size())) : 0.0;
            std::printf("%s %d %.8g %.3g\n", g == 0 ? "all" : "thermal", k, m, err);
        }
    return 0;
}
