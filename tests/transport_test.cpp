#include <QCoreApplication>
#include <cmath>
#include <cstdio>
#include <random>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Rng.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-70s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    {
        std::uint64_t a = initSeed(5, 99), b = a;
        for (int i = 0; i < 1000; ++i) prn(&a);
        std::uint64_t jumped = futureSeed(1000, b);
        check(a == jumped, "RNG skip-ahead equals stepping");
        std::uint64_t s = initSeed(1, 1);
        double mean = 0, mean2 = 0;
        const int n = 2000000;
        for (int i = 0; i < n; ++i) {
            const double x = prn(&s);
            mean += x;
            mean2 += x * x;
        }
        mean /= n;
        mean2 /= n;
        check(std::abs(mean - 0.5) < 1e-3 && std::abs(mean2 - 1.0 / 3.0) < 1e-3, "RNG uniform mean and second moment");
    }

    const QByteArray path = qgetenv("KEFF_TEST_DATA");
    if (path.isEmpty()) {
        std::printf("KEFF_TEST_DATA not set: skipping data-dependent tests\n");
        return failures;
    }
    NuclearLibrary& lib = NuclearLibrary::instance();
    check(lib.load(QString::fromUtf8(path)), "nuclear data library loads");

    const double edge = 20.0;
    Project p;
    p.title = "Attenuation";
    p.mode = SimMode::SteadyState;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = 40000;
    p.settings.batches = 10;
    p.settings.inactiveBatches = 0;
    TallyDef t;
    t.name = "Uncollided flux";
    t.score = "flux";
    t.energyMinEv = 1.0e6 * (1.0 - 1e-9);
    t.energyMaxEv = 1.0e6 * (1.0 + 1e-9);
    t.resolution = 10;
    p.tallies.append(t);
    TallyDef all;
    all.name = "Total flux";
    all.score = "flux";
    all.resolution = 10;
    p.tallies.append(all);
    TallyDef tot;
    tot.name = "Total rate";
    tot.score = "total";
    tot.resolution = 10;
    p.tallies.append(tot);
    Body cube;
    cube.id = p.newId();
    cube.kind = BodyKind::Primitive;
    cube.primitive = PrimitiveKind::Cuboid;
    cube.params = {edge, edge, edge, 0};
    cube.transform.position = {0, 0, -edge / 2};
    cube.material.components = {{"H1", 100.0}};
    cube.material.density = 0.1;
    cube.name = "Hydrogen cube";
    p.bodies.push_back(cube);
    Body src;
    src.id = p.newId();
    src.kind = BodyKind::PointSource;
    src.name = "Source";
    src.source.enabled = true;
    src.source.spectrum = SpectrumType::Monoenergetic;
    src.source.energyMeV = 1.0;
    src.source.intensity = 1.0;
    p.bodies.push_back(src);

    QString error;
    QStringList warnings;
    auto model = TransportModel::build(p, TransportOptions{}, &error, &warnings, nullptr);
    check(model != nullptr, "attenuation model builds");
    if (!model) return 1;
    RunCallbacks cb;
    const SimulationResults res = runSimulation(p, *model, cb);
    check(res.ok, "fixed-source run completes");
    check(res.lostParticles == 0, "no particles lost in the geometry");

    MicroXs micro;
    const Nuclide& h1 = *model->nuclides[0];
    h1.calculateXs(1.0e6, 1, 0, micro);
    const double sigma = model->materials[1].density[0] * micro.total;
    std::mt19937_64 gen(3);
    std::uniform_real_distribution<double> uni(0.0, 1.0);
    double expected = 0.0;
    const int samples = 4000000;
    for (int i = 0; i < samples; ++i) {
        const double mu = 2.0 * uni(gen) - 1.0, phi = 2.0 * M_PI * uni(gen);
        const double s = std::sqrt(1.0 - mu * mu);
        const double m = std::max({std::abs(s * std::cos(phi)), std::abs(s * std::sin(phi)), std::abs(mu)});
        const double len = edge / 2.0 / m;
        expected += (1.0 - std::exp(-sigma * len)) / sigma;
    }
    expected /= samples;

    auto integral = [&](const TallyResult& r) {
        double sum = 0.0, var = 0.0;
        const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
        for (std::size_t i = 0; i < r.mean.size(); ++i) {
            sum += r.mean[i] * voxel;
            var += r.stdev[i] * voxel * r.stdev[i] * voxel;
        }
        return std::pair<double, double>(sum, std::sqrt(var));
    };
    const auto uncollided = integral(res.tallies[0]);
    const auto collisionRate = integral(res.tallies[2]);
    std::printf("Sigma_t(1 MeV, H1) = %.5f /cm\n", sigma);
    std::printf("uncollided track length: simulated %.5f +- %.5f, analytic %.5f\n", uncollided.first, uncollided.second, expected);
    check(std::abs(uncollided.first - expected) < 4.0 * uncollided.second + 1e-4, "uncollided flux integral matches the analytic value");
    const auto totalFlux = integral(res.tallies[1]);
    check(totalFlux.first > uncollided.first, "total flux exceeds uncollided flux");
    std::printf("collisions per source neutron in the cube: %.4f +- %.4f\n", collisionRate.first, collisionRate.second);
    check(collisionRate.first > 0.0 && collisionRate.first < 60.0, "collision rate is physically reasonable");
    check(res.leakage.mean > 0.5, "most neutrons leak from the thin hydrogen cube");
    std::printf(failures ? "FAILED (%d)\n" : "TRANSPORT OK\n", failures);
    return failures;
}
