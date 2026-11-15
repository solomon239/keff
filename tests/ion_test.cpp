#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/PhotonData.h"
#include "transport/Rng.h"
#include "transport/Simulation.h"
#include "transport/TransportModel.h"
#include "transport/charged/IonPhysics.h"

using namespace keff;
using namespace keff::transport;
using namespace keff::transport::charged;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-90s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

struct Reference {
    std::vector<double> energy;
    QJsonObject materials;
};

Reference load(const char* path) {
    QFile f(QString::fromUtf8(path));
    f.open(QIODevice::ReadOnly);
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    Reference r;
    for (const QJsonValue& v : o["energy"].toArray()) r.energy.push_back(v.toDouble());
    r.materials = o["materials"].toObject();
    return r;
}

struct Built {
    std::vector<std::unique_ptr<PhotonInteraction>> keep;
    std::unique_ptr<IonTables> tables;
    double density = 1.0;
};

Built build(const std::string& dir, const std::vector<std::pair<std::string, std::pair<int, int>>>& parts, double rho, int excludeZ = 0) {
    Built b;
    BremsstrahlungGrid grid;
    std::vector<BremsstrahlungComponent> comps;
    std::vector<double> a;
    double mass = 0.0;
    for (const auto& [name, ca] : parts) mass += ca.first * ca.second;
    for (const auto& [name, ca] : parts) {
        b.keep.push_back(PhotonInteraction::load(dir + "/" + name + ".h5", name, &grid, 1000.0));
        comps.push_back({b.keep.back().get(), rho * 0.602214076 * ca.first / mass});
        a.push_back(ca.second);
    }
    b.tables = buildIonTables(comps, a, rho, excludeZ);
    b.density = rho;
    return b;
}

double compare(const Built& b, const Reference& ref, const char* material, bool alpha, double eMin, double eMax, double* worstE) {
    const QJsonArray arr = ref.materials[QString::fromUtf8(material)].toArray();
    double worst = 0.0;
    for (int i = 0; i < arr.size(); ++i) {
        const double e = ref.energy[static_cast<std::size_t>(i)];
        if (e < eMin || e > eMax) continue;
        const double mine = (alpha ? interpolateLogLog(b.tables->energyAlpha, b.tables->sAlpha, e * 1e6) : interpolateLogLog(b.tables->energy, b.tables->sProton, e * 1e6)) * 1e-6 / b.density;
        const double d = std::abs(mine / arr[i].toDouble() - 1.0);
        if (d > worst) {
            worst = d;
            *worstE = e;
        }
    }
    return worst;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(charged);
    const char* env = std::getenv("KEFF_TEST_PHOTON");
    if (!env) return 1;
    const std::string dir = env;
    const Reference pstar = load(":/charged/pstar.json");
    const Reference astar = load(":/charged/astar.json");
    struct Case {
        const char* label;
        const char* g4;
        std::vector<std::pair<std::string, std::pair<int, int>>> parts;
        double rho;
    };
    const std::vector<Case> cases = {{"water", "G4_WATER", {{"H", {2, 1}}, {"O", {1, 16}}}, 1.0},
                                     {"polyethylene", "G4_POLYETHYLENE", {{"C", {1, 12}}, {"H", {2, 1}}}, 0.94},
                                     {"aluminium oxide", "G4_ALUMINUM_OXIDE", {{"Al", {2, 27}}, {"O", {3, 16}}}, 3.97},
                                     {"silicon dioxide", "G4_SILICON_DIOXIDE", {{"Si", {1, 28}}, {"O", {2, 16}}}, 2.32}};
    for (const Case& c : cases) {
        const Built b = build(dir, c.parts, c.rho);
        double ep = 0.0;
        double ea = 0.0;
        double el = 0.0;
        double eal = 0.0;
        const double lowP = compare(b, pstar, c.g4, false, 0.05, 0.5, &el);
        const double lowA = compare(b, astar, c.g4, true, 0.5, 1.5, &eal);
        const double wp = compare(b, pstar, c.g4, false, 0.5, 2.0, &ep);
        const double wa = compare(b, astar, c.g4, true, 1.5, 10.0, &ea);
        std::printf("   %-16s proton 0.5-2 MeV: %.2f %% (at %g MeV), 0.05-0.5 MeV: %.1f %%; alpha 1.5-10 MeV: %.2f %% (at %g MeV), 0.5-1.5 MeV: %.1f %%  (largest deviation from the NIST compound table)\n", c.label, 100 * wp, ep, 100 * lowP, 100 * wa, ea, 100 * lowA);
        check(wp < 0.06 && wa < 0.06, (std::string(c.label) + ": Bragg-additivity stopping powers within 6 percent (proton 0.5-2 MeV) and 6 percent (alpha 1.5-10 MeV) of NIST").c_str());
    }
    struct Leave {
        const char* g4;
        const char* element;
        int z;
        int a;
        double rho;
    };
    for (const Leave& l : {Leave{"G4_Cu", "Cu", 29, 64, 8.96}, Leave{"G4_Al", "Al", 13, 27, 2.699}, Leave{"G4_Si", "Si", 14, 28, 2.33}, Leave{"G4_Fe", "Fe", 26, 56, 7.874}}) {
        const Built b = build(dir, {{l.element, {1, l.a}}}, l.rho, l.z);
        double ep = 0.0;
        double ea = 0.0;
        const double wp = compare(b, pstar, l.g4, false, 0.3, 2.0, &ep);
        const double wa = compare(b, astar, l.g4, true, 1.5, 10.0, &ea);
        std::printf("   %s left out of the tables and interpolated in Z: proton %.1f %% (at %g MeV), alpha %.1f %% (at %g MeV)\n", l.element, 100 * wp, ep, 100 * wa, ea);
        check(wp < 0.2 && wa < 0.2, (std::string(l.element) + ": interpolation in Z for an element without NIST table within 20 percent").c_str());
    }
    const Built water = build(dir, {{"H", {2, 1}}, {"O", {1, 16}}}, 1.0);
    {
        double worst = 0.0;
        double worstE = 0.0;
        const QJsonArray arr = astar.materials["G4_WATER"].toArray();
        for (int i = 0; i < arr.size(); ++i) {
            const double e = astar.energy[static_cast<std::size_t>(i)];
            if (e < 1.5 || e > 10.0) continue;
            const double q = ionEffectiveCharge(*water.tables, 2, kAlphaMassEv, e * 1e6, nullptr);
            const double scaled = q * q * interpolateLogLog(water.tables->energy, water.tables->sProton, e * 1e6 * kProtonMassEv / kAlphaMassEv) * 1e-6;
            const double d = std::abs(scaled / arr[i].toDouble() - 1.0);
            if (d > worst) {
                worst = d;
                worstE = e;
            }
        }
        std::printf("   alpha stopping from effective charge squared times proton stopping, 1.5-10 MeV, against ASTAR: largest deviation %.1f %% at %g MeV\n", 100 * worst, worstE);
        check(worst < 0.1, "alpha stopping power from the Geant4 effective charge and the proton table within 10 percent of ASTAR above 1.5 MeV");
    }
    {
        const IonTables& t = *water.tables;
        const double q1 = ionEffectiveCharge(t, 6, 12.0 * kAtomicMassEv, 12.0 * 150.0e6, nullptr);
        const double q2 = ionEffectiveCharge(t, 6, 12.0 * kAtomicMassEv, 12.0 * 0.1e6, nullptr);
        std::printf("   carbon effective charge: %.3f at 150 MeV/u, %.3f at 0.1 MeV/u\n", q1, q2);
        check(std::abs(q1 - 6.0) < 1e-9 && q2 > 1.0 && q2 < 5.0, "carbon is fully stripped at 150 MeV/u and partly screened at 0.1 MeV/u");
    }
    struct Slab {
        double depth = 0.0;
        double deposit = 0.0;
        double depth2 = 0.0;
        long n = 0;
    };
    auto run = [&](int z, int a, double energy, long n) {
        Slab s;
        std::uint64_t seed = 31;
        const double mass = ionMass(z, a);
        for (long i = 0; i < n; ++i) {
            double e = energy;
            Vec3 r{0, 0, 0};
            Vec3 u{0, 0, 1};
            double dep = 0.0;
            while (e > 0.0) {
                const ChargedStep st = ionStep(*water.tables, z, mass, e, r, u, 1.0e9, &seed);
                dep += st.deposit;
                if (st.stopped) break;
            }
            s.deposit += dep;
            s.depth += r.z;
            s.depth2 += r.z * r.z;
            ++s.n;
        }
        return s;
    };
    {
        const Slab s = run(1, 1, 10.0e6, 4000);
        const double mean = s.depth / s.n;
        const double sd = std::sqrt(std::max(0.0, s.depth2 / s.n - mean * mean));
        const double csda = interpolateLogLog(water.tables->energy, water.tables->csdaProton, 10.0e6);
        std::printf("   10 MeV proton in water: CSDA range from the tables %.4f cm, mean projected depth %.4f cm, relative spread %.2f %%\n", csda, mean, 100 * sd / mean);
        check(std::abs(s.deposit / s.n / 10.0e6 - 1.0) < 1e-9, "10 MeV protons deposit exactly their energy in a water block");
        check(std::abs(mean / csda - 1.0) < 0.02, "mean projected depth of 10 MeV protons within 2 percent of the CSDA range of the tables");
        check(sd / mean > 0.005 && sd / mean < 0.02, "relative range straggling of 10 MeV protons between 0.5 and 2 percent");
    }
    {
        const Slab s = run(2, 4, 5.5e6, 4000);
        const double mean = s.depth / s.n;
        const double csda = interpolateLogLog(water.tables->energyAlpha, water.tables->csdaAlpha, 5.5e6);
        std::printf("   5.5 MeV alpha in water: CSDA range from the tables %.5f cm, mean projected depth %.5f cm\n", csda, mean);
        check(std::abs(s.deposit / s.n / 5.5e6 - 1.0) < 1e-9 && std::abs(mean / csda - 1.0) < 0.03, "5.5 MeV alphas deposit all energy and stop within 3 percent of the CSDA range");
    }
    {
        const Slab s = run(6, 12, 300.0e6, 500);
        const double mean = s.depth / s.n;
        std::printf("   300 MeV carbon-12 in water: mean projected depth %.3f cm (stopping from effective charge scaling, no reference run)\n", mean);
        check(std::abs(s.deposit / s.n / 300.0e6 - 1.0) < 1e-9 && mean > 0.15 && mean < 0.3, "300 MeV carbon ions deposit all energy; depth consistent with 12/36 of the 25 MeV proton range");
    }
    const char* dataEnv = std::getenv("KEFF_TEST_DATA");
    if (dataEnv) {
        NuclearLibrary& lib = NuclearLibrary::instance();
        check(lib.load(QString::fromUtf8(dataEnv)), "nuclear data library loads");
        for (const ParticleType type : {ParticleType::Proton, ParticleType::Alpha, ParticleType::HeavyIon}) {
            Project proj;
            proj.title = "Ion cube";
            proj.mode = SimMode::SteadyState;
            proj.background = Material{};
            proj.background.components = {{"H1", 100.0}};
            proj.background.density = 1e-12;
            proj.settings.particlesPerBatch = 500;
            proj.settings.batches = 4;
            proj.settings.inactiveBatches = 0;
            proj.settings.transportIons = true;
            TallyDef heat;
            heat.name = "Heating";
            heat.score = "heating";
            heat.particles = QStringList{particleName(type)};
            heat.resolution = 8;
            heat.energyMaxEv = 1.0e9;
            proj.tallies.append(heat);
            Body cube;
            cube.id = proj.newId();
            cube.kind = BodyKind::Primitive;
            cube.primitive = PrimitiveKind::Cuboid;
            cube.params = {2.0, 2.0, 2.0, 0};
            cube.transform.position = {0, 0, -1.0};
            cube.material.components = {{"H1", 66.67}, {"O16", 33.33}};
            cube.material.density = 1.0;
            cube.name = "Water";
            proj.bodies.push_back(cube);
            Body src;
            src.id = proj.newId();
            src.kind = BodyKind::PointSource;
            src.name = "Source";
            src.source.enabled = true;
            src.source.particle = type;
            src.source.heavyIonZ = 6;
            src.source.heavyIonA = 12;
            src.source.spectrum = SpectrumType::Monoenergetic;
            src.source.energyMeV = type == ParticleType::Proton ? 10.0 : (type == ParticleType::Alpha ? 5.5 : 300.0);
            src.source.intensity = 1.0;
            proj.bodies.push_back(src);
            QString err;
            QStringList warnings;
            auto model = TransportModel::build(proj, TransportOptions{}, &err, &warnings, nullptr);
            check(model != nullptr, "the model with an ion source builds");
            if (!model) continue;
            RunCallbacks cb;
            const SimulationResults res = runSimulation(proj, *model, cb);
            const double energyEv = src.source.energyMeV * 1e6;
            check(res.ok && res.lostParticles == 0, (std::string("run completes, ") + particleName(type).toStdString()).c_str());
            if (!res.ok) continue;
            const TallyResult& h = res.tallies[0];
            const double hv = (h.hi.x - h.lo.x) / h.nx * (h.hi.y - h.lo.y) / h.ny * (h.hi.z - h.lo.z) / h.nz;
            double deposited = 0.0;
            for (double m : h.mean) deposited += m * hv;
            std::printf("   %s source %.1f MeV in a water cube: tally %.4f MeV, total deposited %.4f MeV\n", particleName(type).toStdString().c_str(), src.source.energyMeV, deposited * 1e-6, res.depositedEnergy.mean * 1e-6);
            check(h.particle == particleName(type), "the result carries the particle name");
            check(std::abs(deposited / energyEv - 1.0) < 1e-6 && std::abs(res.depositedEnergy.mean / energyEv - 1.0) < 1e-6, "the energy deposition tally equals the source energy");
        }
    }
    std::printf("CHARGED ION %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
