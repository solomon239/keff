#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <cmath>
#include <cstdio>
#include <random>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "data/NuclearLibrary.h"
#include "verification_common.h"
#include "verification_models.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}

std::unique_ptr<TransportModel> build(const Project& p) {
    QString error;
    QStringList warnings;
    auto model = TransportModel::build(p, TransportOptions{}, &error, &warnings, nullptr);
    if (!model) std::printf("model error: %s\n", error.toUtf8().constData());
    return model;
}

Project mixedShapes() {
    Project p = verification::lattice(3, 3, 2, 500, 6, 2);
    const Material m = verification::atoms({{"U235", 0.045}});
    const PrimitiveKind kinds[6] = {PrimitiveKind::Sphere, PrimitiveKind::Cone, PrimitiveKind::HexagonalPrism,
                                    PrimitiveKind::Pyramid, PrimitiveKind::Cuboid, PrimitiveKind::Tube};
    for (int i = 0; i < 6; ++i) {
        Body b = verification::solid(p, kinds[i], primitives::defaultParams(kinds[i]), {-150.0 + 55.0 * i, 60.0, 0.0}, m);
        b.transform.euler = {17.0 * i, 11.0, 23.0 * i};
        p.bodies.push_back(b);
    }
    return p;
}

void testTreeGeometry() {
    const Project p = mixedShapes();
    auto linear = build(p);
    auto tree = build(p);
    if (!linear || !tree) {
        check(false, "geometry models build");
        return;
    }
    linear->buildCellTrees(1000000);
    tree->buildCellTrees(0);
    std::mt19937_64 gen(5);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    long long differences = 0, inside = 0;
    for (int i = 0; i < 200000; ++i) {
        Vec3 r;
        for (int a = 0; a < 3; ++a) {
            const double lo = linear->assembly.lo[a] - 2.0, hi = linear->assembly.hi[a] + 2.0;
            r[a] = lo + (hi - lo) * unit(gen);
        }
        if (i % 2) r = {-3.0 + 6.0 * unit(gen), -3.0 + 6.0 * unit(gen), 6.0 * unit(gen)};
        const double mu = 2.0 * unit(gen) - 1.0, phi = 6.283185307179586 * unit(gen);
        const double s = std::sqrt(1.0 - mu * mu);
        const Vec3 u{s * std::cos(phi), s * std::sin(phi), mu};
        const int a = linear->findCell(r, u, 0);
        const int b = tree->findCell(r, u, 0);
        if (a != b) ++differences;
        if (a >= 0) ++inside;
        int h1 = 0, h2 = 0;
        const double d1 = linear->distanceToBoundary(a, r, u, 0, &h1);
        const double d2 = tree->distanceToBoundary(a, r, u, 0, &h2);
        if (d1 != d2 || h1 != h2) ++differences;
    }
    std::printf("     %lld of 200000 points inside a body, %lld differences\n", inside, differences);
    check(differences == 0 && inside > 1000, "hierarchy and linear search give identical cells, distances and surfaces");

#ifdef _OPENMP
    const int threads = omp_get_max_threads();
    omp_set_num_threads(1);
#endif
    const Project run = verification::lattice(4, 4, 2, 1000, 8, 3);
    auto m1 = build(run);
    auto m2 = build(run);
    m1->buildCellTrees(1000000);
    m2->buildCellTrees(0);
    const SimulationResults a = runSimulation(run, *m1, RunCallbacks{});
    const SimulationResults b = runSimulation(run, *m2, RunCallbacks{});
    bool same = a.ok && b.ok && a.kCombined.mean == b.kCombined.mean && a.leakage.mean == b.leakage.mean && a.tallies.size() == b.tallies.size();
    for (std::size_t i = 0; same && i < a.tallies.size(); ++i) same = a.tallies[i].mean == b.tallies[i].mean;
    std::printf("     k %.10f and %.10f\n", a.kCombined.mean, b.kCombined.mean);
    check(same && !m2->cellTrees.empty() && m1->cellTrees.empty(), "single-thread eigenvalue run is bit-for-bit identical with and without the hierarchy");
#ifdef _OPENMP
    omp_set_num_threads(threads);
#endif
}

void testRotatedBounds() {
    Project p;
    p.mode = SimMode::SteadyState;
    p.background = verification::atoms({{"H1", 1e-12}});
    Body c = verification::solid(p, PrimitiveKind::Cylinder, {10.0, 4.0, 0, 0}, {0, 0, 0}, verification::atoms({{"H1", 0.05}}));
    c.transform.euler = {0.0, 0.0, 180.0 / 64.0};
    p.bodies.push_back(c);
    auto model = build(p);
    if (!model) {
        check(false, "rotated cylinder builds");
        return;
    }
    const int cell = model->findCell({9.995, 0.0, 2.0}, {1, 0, 0}, 0);
    check(cell == 0, "a point just inside a rotated cylinder is assigned to the cylinder");
}

void testMovingWedge(int particles, bool table) {
    const double width = 6.0, height = 10.0, energy = 2.0;
    const int steps[6] = {1, 2, 4, 8, 16, 64};
    bool good = true;
    for (int n : steps) {
        if (!table && n == 64) continue;
        Project p;
        p.mode = SimMode::Transient;
        p.background = verification::atoms({{"H1", 1e-12}});
        p.settings.particlesPerBatch = particles / 10;
        p.settings.batches = 10;
        p.settings.startTime = 0.0;
        p.settings.endTime = 1.0;
        p.settings.timeSteps = n;
        p.settings.seed = 3;
        p.settings.bremsstrahlung = false;
        const Material lead = verification::atoms({{"Pb208", 0.0330}});
        Body wedge = verification::solid(p, PrimitiveKind::TriangularPrism, {width, 4.0, height, 0}, {0, 0, -height}, lead);
        Motion m;
        m.kind = MotionKind::Translate;
        m.delta = {0, 0, height};
        m.startTime = 0.0;
        m.endTime = 1.0;
        wedge.motions.append(m);
        p.bodies.push_back(wedge);
        p.bodies.push_back(verification::solid(p, PrimitiveKind::Cuboid, {1.0, 4.0, 4.0, 0}, {200.0, 0, -2.0}, verification::atoms({{"H1", 1e-12}})));
        Body src;
        src.id = p.newId();
        src.kind = BodyKind::BeamSource;
        src.name = "Beam";
        src.transform.position = {-20.0, 0, 0};
        src.source.enabled = true;
        src.source.particle = ParticleType::Photon;
        src.source.direction = {1, 0, 0};
        src.source.energyMeV = energy;
        src.source.intensity = 1.0;
        p.bodies.push_back(src);
        TallyDef t;
        t.name = "uncollided";
        t.score = "flux";
        t.particles = QStringList{QStringLiteral("Photon")};
        t.energyMinEv = energy * 1e6 * 0.999999;
        t.energyMaxEv = energy * 1e6 * 1.000001;
        t.resolution = 442;
        p.tallies.append(t);
        auto model = build(p);
        if (!model) {
            good = false;
            continue;
        }
        double sigma = 0.0, coherent = 0.0;
        const TransportMaterial* mat = nullptr;
        for (const TransportCell& c : model->cells) {
            const TransportMaterial& candidate = model->materials[static_cast<std::size_t>(c.material)];
            if (candidate.massDensity > 1.0) mat = &candidate;
        }
        for (std::size_t j = 0; mat && j < mat->nuclide.size(); ++j) {
            PhotonXs xs;
            model->elements[static_cast<std::size_t>(mat->element[j])]->calculateXs(energy * 1e6, xs);
            sigma += mat->density[j] * xs.total;
            coherent += mat->density[j] * xs.coherent;
        }
        const SimulationResults r = runSimulation(p, *model, RunCallbacks{});
        if (!r.ok || r.tallies.empty()) {
            std::printf("run error %s\n", r.error.toUtf8().constData());
            good = false;
            continue;
        }
        const TallyResult& f = r.tallies.front();
        const double dx = (f.hi.x - f.lo.x) / f.nx, dy = (f.hi.y - f.lo.y) / f.ny, dz = (f.hi.z - f.lo.z) / f.nz;
        double sum = 0.0;
        for (int k = 0; k < f.nt; ++k)
            for (int i = 0; i < f.nx; ++i) {
                const double lo = f.lo.x + i * dx, hi = lo + dx;
                const double overlap = std::max(0.0, std::min(hi, 200.5) - std::max(lo, 199.5)) / dx;
                if (overlap <= 0.0) continue;
                for (int j = 0; j < f.ny * f.nz; ++j)
                    sum += overlap * f.mean[(static_cast<std::size_t>(k) * f.nx + i) * static_cast<std::size_t>(f.ny * f.nz) + j] * dx * dy * dz;
            }
        double expected = 0.0, upper = 0.0;
        for (int k = 0; k < n; ++k) {
            expected += std::exp(-sigma * width * (k + 0.5) / n) / n;
            upper += std::exp(-(sigma - coherent) * width * (k + 0.5) / n) / n;
        }
        const double exact = (1.0 - std::exp(-sigma * width)) / (sigma * width);
        const double se = std::sqrt(exact * (1.0 - exact) / particles);
        std::printf("     steps %3d  mu %.5f /cm  KEFF %.6f  midpoint rule %.6f (without coherent %.6f)  continuous %.6f  step error %+.3f%%  KEFF-midpoint %+.2f sigma\n", n, sigma, sum,
                    expected, upper, exact, (expected / exact - 1.0) * 100.0, (sum - expected) / se);
        if (sum - expected < -4.0 * se || sum - upper > 4.0 * se) good = false;
    }
    check(good, "a wedge moving through a beam reproduces the midpoint-pose analytic transmission for every number of time steps");
}

void testCurrent() {
    Project p;
    p.mode = SimMode::SteadyState;
    p.background = verification::atoms({{"H1", 1e-12}});
    p.settings.particlesPerBatch = 4000;
    p.settings.batches = 10;
    p.settings.seed = 21;
    p.bodies.push_back(verification::solid(p, PrimitiveKind::Cuboid, {20.0, 8.0, 8.0, 0}, {0, 0, -4.0}, verification::atoms({{"H1", 0.0668}, {"O16", 0.0334}})));
    Body src;
    src.id = p.newId();
    src.kind = BodyKind::BeamSource;
    src.name = "Beam";
    src.transform.position = {-20.0, 0, 0};
    src.source.enabled = true;
    src.source.particle = ParticleType::Neutron;
    src.source.direction = {1, 0, 0};
    src.source.energyMeV = 2.0;
    src.source.intensity = 1.0;
    p.bodies.push_back(src);
    p.background = verification::atoms({{"H1", 1e-12}});
    for (int c = 0; c < 4; ++c) {
        TallyDef t;
        t.name = QStringLiteral("t%1").arg(c);
        t.score = c < 3 ? "current" : "flux";
        t.component = c < 3 ? c : 2;
        t.particles = QStringList{QStringLiteral("Neutron")};
        t.energyMinEv = 1.999999e6;
        t.energyMaxEv = 2.000001e6;
        t.resolution = 8;
        p.tallies.append(t);
    }
    auto model = build(p);
    if (!model) {
        check(false, "current model builds");
        return;
    }
    const SimulationResults r = runSimulation(p, *model, RunCallbacks{});
    double total[4] = {0, 0, 0, 0};
    for (const TallyResult& t : r.tallies) {
        const int c = t.def.name.mid(1).toInt();
        for (std::size_t i = 0; i < static_cast<std::size_t>(t.nx) * t.ny * t.nz; ++i) total[c] += t.mean[i];
    }
    std::printf("     uncollided beam: current x %.8g y %.3g z %.3g flux %.8g\n", total[0], total[1], total[2], total[3]);
    check(r.ok && total[3] > 0.0 && std::abs(total[0] / total[3] - 1.0) < 1e-9 && std::abs(total[1]) < 1e-9 * total[3] &&
              std::abs(total[2]) < 1e-9 * total[3],
          "current density of an uncollided beam equals the flux along the beam and is zero across it");
}

void testNaturalCarbon() {
    Material m = verification::atoms({{"C", 0.0851}});
    const ResolvedMaterial r = resolveMaterial(m);
    const bool one = r.ok && r.nuclides.size() == 1 && r.nuclides[0].name == "C0";
    std::printf("     natural carbon resolves to %s, mean mass %.4f\n", one ? "C0" : "something else", r.meanAtomicMass);
    check(one && std::abs(r.meanAtomicMass - 12.011) < 0.01, "natural carbon resolves to the library's elemental C0 with the natural mean mass");
}

void testMovingMany() {
    Project p = verification::lattice(6, 6, 2, 500, 6, 2);
    p.mode = SimMode::Transient;
    p.settings.startTime = 0.0;
    p.settings.endTime = 1.0;
    p.settings.timeSteps = 3;
    for (Body& b : p.bodies) {
        Motion m;
        m.kind = MotionKind::Translate;
        m.delta = {0.0, 0.0, 1.5};
        m.startTime = 0.0;
        m.endTime = 1.0;
        b.motions.append(m);
    }
    auto a = build(p);
    auto b = build(p);
    if (!a || !b) {
        check(false, "moving many-body model builds");
        return;
    }
    a->buildCellTrees(1000000);
    b->buildCellTrees(0);
    bool same = !b->cellTrees.empty() && a->stepCells.size() == b->stepCells.size() && b->cellTrees.size() == b->stepCells.size();
    std::mt19937_64 gen(9);
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    long long diff = 0;
    for (int step = 0; same && step < static_cast<int>(a->stepCells.size()); ++step)
        for (int i = 0; i < 40000; ++i) {
            const Vec3 r{-8.0 + 16.0 * unit(gen), -8.0 + 16.0 * unit(gen), -2.0 + 12.0 * unit(gen)};
            const double mu = 2.0 * unit(gen) - 1.0, phi = 6.283185307179586 * unit(gen);
            const double sn = std::sqrt(1.0 - mu * mu);
            const Vec3 u{sn * std::cos(phi), sn * std::sin(phi), mu};
            const int c1 = a->findCell(r, u, step), c2 = b->findCell(r, u, step);
            int h1 = 0, h2 = 0;
            const double d1 = a->distanceToBoundary(c1, r, u, step, &h1), d2 = b->distanceToBoundary(c2, r, u, step, &h2);
            if (c1 != c2 || d1 != d2 || h1 != h2) ++diff;
        }
    std::printf("     %zu steps, %lld differences\n", a->stepCells.size(), diff);
    check(same && diff == 0, "hierarchy equals linear search in every pose of a moving many-body model");
}

bool within(const char* name, const QJsonArray& got, const QJsonArray& reference, double limit) {
    const double a = got[0].toDouble(), ea = got[1].toDouble(), b = reference[0].toDouble(), eb = reference[1].toDouble();
    const double sigma = std::hypot(ea, eb);
    const double z = sigma > 0.0 ? (a - b) / sigma : 0.0;
    std::printf("     %-28s KEFF %.6g  OpenMC %.6g  %+.2f sigma\n", name, a, b, z);
    return std::abs(z) < limit;
}

void testReferences(const QString& folder) {
    QFile f(folder + "/reference.json");
    if (!f.open(QIODevice::ReadOnly)) {
        check(false, "reference.json can be read");
        return;
    }
    const QJsonObject all = QJsonDocument::fromJson(f.readAll()).object().value("cases").toObject();
    for (auto it = all.begin(); it != all.end(); ++it) {
        const QJsonObject ref = it.value().toObject();
        QJsonObject got;
        QString error;
        if (!verification::runCase(folder + "/" + it.key() + ".kfs", ref.value("runs").toInt(), &got, &error)) {
            std::printf("     %s: %s\n", it.key().toUtf8().constData(), error.toUtf8().constData());
            check(false, "reference case runs");
            continue;
        }
        bool good = true;
        std::printf("     case %s\n", it.key().toUtf8().constData());
        if (ref.contains("k")) good &= within("k-effective", got.value("k").toArray(), ref.value("k").toArray(), 4.5);
        good &= within("leakage", got.value("leakage").toArray(), ref.value("leakage").toArray(), 4.5);
        const QJsonObject tallies = ref.value("tallies").toObject();
        for (auto t = tallies.begin(); t != tallies.end(); ++t) {
            const QJsonArray bins = t.value().toArray();
            const QJsonArray mine = got.value("tallies").toObject().value(t.key()).toArray();
            for (int b = 0; b < bins.size() && b < mine.size(); ++b)
                good &= within(t.key().toUtf8().constData(), mine[b].toArray(), bins[b].toArray(), 4.5);
            if (mine.isEmpty()) good = false;
        }
        const QString label = QStringLiteral("%1 agrees with the stored OpenMC reference within 4.5 sigma").arg(it.key());
        check(good, label.toUtf8().constData());
        if (it.key() == "iron_urr") {
            const QJsonObject mine = got.value("tallies").toObject();
            const double capture = mine.value("capture|Neutron").toArray()[0].toArray()[0].toDouble();
            const double reaction = mine.value("ngamma|Neutron").toArray()[0].toArray()[0].toDouble();
            const double absorption = mine.value("absorption|Neutron").toArray()[0].toArray()[0].toDouble();
            const double fission = mine.value("fission|Neutron").toArray()[0].toArray()[0].toDouble();
            std::printf("     capture %.8g  MT102 %.8g  absorption-fission %.8g\n", capture, reaction, absorption - fission);
            check(capture == reaction && std::abs(capture / (absorption - fission) - 1.0) < 1e-3,
                  "capture and MT 102 rates use the sampled unresolved-resonance cross section");
        }
    }
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 3) {
        std::printf("usage: verification_test DATA_DIR REFERENCE_DIR [motion]\n");
        return 2;
    }
    if (!NuclearLibrary::instance().load(QString::fromUtf8(argv[1]))) {
        std::printf("library failed to load\n");
        return 1;
    }
    if (argc > 3) {
        testMovingWedge(4000000, true);
    } else {
        testTreeGeometry();
        testRotatedBounds();
        testCurrent();
        testNaturalCarbon();
        testMovingMany();
        testMovingWedge(200000, false);
        testReferences(QString::fromUtf8(argv[2]));
    }
    std::printf("VERIFICATION %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
