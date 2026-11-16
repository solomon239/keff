#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

#include <QCoreApplication>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/PhotonData.h"
#include "transport/Rng.h"
#include "transport/Simulation.h"
#include "transport/TransportModel.h"
#include "transport/charged/IonPhysics.h"
#include "transport/charged/ReactionPhysics.h"

using namespace keff;
using namespace keff::transport;
using namespace keff::transport::charged;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-92s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

struct Part {
    const char* nuclide;
    double count;
};

struct Medium {
    const char* name;
    std::vector<Part> parts;
    double reference;
};

struct Built {
    std::vector<std::unique_ptr<PhotonInteraction>> keep;
    std::unique_ptr<IonTables> ions;
    std::unique_ptr<ReactionTables> reactions;
};

int massNumber(const std::string& nuclide) {
    std::size_t k = 0;
    while (k < nuclide.size() && std::isalpha(static_cast<unsigned char>(nuclide[k]))) ++k;
    return std::atoi(nuclide.c_str() + k);
}

Built build(const std::string& photonDir, const std::vector<Part>& parts) {
    Built b;
    BremsstrahlungGrid grid;
    std::map<std::string, std::size_t> byElement;
    std::vector<BremsstrahlungComponent> comps;
    std::vector<double> a;
    std::vector<std::pair<std::string, double>> nuclides;
    double mass = 0.0;
    for (const Part& p : parts) mass += p.count * massNumber(p.nuclide);
    for (const Part& p : parts) {
        std::string sym = p.nuclide;
        sym = sym.substr(0, sym.find_first_of("0123456789"));
        if (!byElement.count(sym)) {
            b.keep.push_back(PhotonInteraction::load(photonDir + "/" + sym + ".h5", sym, &grid, 1000.0));
            byElement[sym] = comps.size();
            comps.push_back({b.keep.back().get(), 0.0});
            a.push_back(massNumber(p.nuclide));
        }
        const double density = 0.602214076 * p.count / mass;
        comps[byElement[sym]].atomDensity += density;
        nuclides.push_back({p.nuclide, density});
    }
    b.ions = buildIonTables(comps, a, 1.0);
    b.reactions = buildReactionTables(nuclides);
    return b;
}

struct Line {
    double energy;
    double weight;
};

const Line kThorium[] = {{4.0123, 78.2},   {3.9472, 21.7},   {3.8111, 0.069},   {5.42315, 73.4}, {5.34036, 26.0},  {5.211, 0.408},  {5.173, 0.218},
                         {5.138, 0.036},   {5.68537, 94.92}, {5.4486, 5.06},    {5.161, 0.0071}, {5.051, 0.0076},  {5.034, 0.003},  {6.28808, 99.886},
                         {5.747, 0.114},   {6.7783, 99.9981}, {5.985, 0.0019},  {6.08988, 9.746928}, {6.05078, 25.125654}, {5.768, 0.61098}, {5.626, 0.0564258},
                         {5.607, 0.406122}, {5.481, 0.0046722}, {5.345, 0.0003594}, {5.302, 3.9534e-05}, {8.78486, 64.06}};

double thickTargetYield(const Built& b, double energyEv) {
    const int n = 400;
    double sum = 0.0;
    double lastIntegrand = 0.0;
    double lastE = 0.0;
    for (int i = 1; i <= n; ++i) {
        const double e = energyEv * i / n;
        const double s = ionStoppingPower(*b.ions, 2, kAlphaMassEv, e);
        const double integrand = neutronMacroscopic(*b.reactions, true, e) / s;
        sum += 0.5 * (integrand + lastIntegrand) * (e - lastE);
        lastIntegrand = integrand;
        lastE = e;
    }
    return sum;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(charged);
    const char* env = std::getenv("KEFF_TEST_PHOTON");
    if (!env) return 1;
    const std::string dir = env;
    const std::vector<Medium> media = {
        {"Li", {{"Li6", 0.0759}, {"Li7", 0.9241}}, 1.2093e-05},
        {"Be", {{"Be9", 1}}, 1.1959e-04},
        {"B", {{"B10", 0.199}, {"B11", 0.801}}, 2.6050e-05},
        {"C", {{"C12", 0.9893}, {"C13", 0.0107}}, 2.3548e-07},
        {"Al", {{"Al27", 1}}, 3.3369e-06},
        {"Si", {{"Si28", 0.92223}, {"Si29", 0.04685}, {"Si30", 0.03092}}, 4.4300e-07},
        {"BeO", {{"Be9", 1}, {"O16", 0.99757}, {"O17", 0.00038}, {"O18", 0.00205}}, 4.3926e-05},
        {"CaF2", {{"F19", 2}, {"Ca40", 0.96941}, {"Ca42", 0.00647}, {"Ca43", 0.00135}, {"Ca44", 0.02086}, {"Ca46", 0.00004}, {"Ca48", 0.00187}}, 1.0974e-05},
        {"NaF", {{"F19", 1}, {"Na23", 1}}, 1.4219e-05},
        {"Na2CO3", {{"C12", 0.9893}, {"C13", 0.0107}, {"O16", 2.99271}, {"O17", 0.00114}, {"O18", 0.00615}, {"Na23", 2}}, 3.3602e-06},
        {"Al2O3", {{"O16", 2.99271}, {"O17", 0.00114}, {"O18", 0.00615}, {"Al27", 2}}, 1.6949e-06},
        {"SiO2", {{"Si28", 0.92223}, {"Si29", 0.04685}, {"Si30", 0.03092}, {"O16", 1.99514}, {"O17", 0.00076}, {"O18", 0.0041}}, 2.5980e-07},
        {"UC", {{"C12", 0.9893}, {"C13", 0.0107}, {"U235", 0.05}, {"U238", 0.95}}, 3.5983e-08},
        {"PbF2", {{"F19", 2}, {"Pb204", 0.014}, {"Pb206", 0.241}, {"Pb207", 0.221}, {"Pb208", 0.524}}, 6.9773e-06},
        {"UO2", {{"O16", 1.99514}, {"O17", 0.00076}, {"O18", 0.0041}, {"U235", 0.05}, {"U238", 0.95}}, 3.4415e-08}};
    double weightSum = 0.0;
    for (const Line& l : kThorium) weightSum += l.weight;
    int within30 = 0;
    int within50 = 0;
    int compared = 0;
    for (const Medium& m : media) {
        std::string missing;
        for (const Part& part : m.parts)
            if (std::string(part.nuclide).find("O1") != 0 && !reactionLibrary(true).targets.count(part.nuclide) && std::string(part.nuclide).find("C1") != 0) missing = part.nuclide;
        if (!missing.empty()) {
            std::printf("   %-7s not compared: no alpha reaction data bundled for %s (SaG4n reference %.4e)\n", m.name, missing.c_str(), m.reference);
            continue;
        }
        ++compared;
        const Built b = build(dir, m.parts);
        double y = 0.0;
        for (const Line& l : kThorium) y += l.weight / weightSum * thickTargetYield(b, l.energy * 1.0e6);
        std::printf("   %-7s thick-target neutron yield per alpha of the Th-232 chain: KEFF %.4e, SaG4n reference %.4e, ratio %.3f\n", m.name, y, m.reference, y / m.reference);
        if (std::abs(y / m.reference - 1.0) < 0.3) ++within30;
        if (std::abs(y / m.reference - 1.0) < 0.5) ++within50;
    }
    std::printf("   %d of %d compared materials within 30 percent, %d within 50 percent of the SaG4n reference\n", within30, compared, within50);
    check(compared >= 12 && within50 >= 11 && within30 >= 8, "at least 11 of 12 compared chain yields within 50 percent and 8 within 30 percent of the SaG4n reference outputs");
    {
        const Built be = build(dir, {{"Be9", 1}});
        std::uint64_t seed = 77;
        double worst = 0.0;
        long n = 0;
        for (int i = 0; i < 20000; ++i) {
            const bool alpha = i % 2 == 0;
            const double e = alpha ? 1.0e6 * (1.0 + 10.0 * prn(&seed)) : 1.0e6;
            if (!alpha) continue;
            const ReactionOutcome r = sampleReaction(*be.reactions, true, e, Vec3{0, 0, 1}, &seed);
            double sum = 0.0;
            for (const Ejectile& x : r.ejectiles) sum += x.energy;
            if (r.ejectiles.empty() && r.deposit == 0.0) continue;
            worst = std::max(worst, std::abs(e + r.q - r.deposit - sum));
            if (r.deposit < 0.0) worst = 1.0e30;
            ++n;
        }
        const Built ca = build(dir, {{"Ca43", 1}});
        long photons = 0;
        double photonEnergy = 0.0;
        double reactionsForPhotons = 0.0;
        for (int i = 0; i < 4000; ++i) {
            const ReactionOutcome r = sampleReaction(*ca.reactions, true, 11.9e6, Vec3{0, 0, 1}, &seed);
            if (r.ejectiles.empty()) continue;
            ++reactionsForPhotons;
            for (const Ejectile& x : r.ejectiles)
                if (x.species == ReactionSpecies::Gamma) {
                    ++photons;
                    photonEnergy += x.energy;
                }
        }
        std::printf("   11.9 MeV alpha on Ca-43: %.2f photons per reaction, mean photon energy %.2f MeV\n", photons / reactionsForPhotons, photonEnergy / std::max<long>(photons, 1) * 1e-6);
        check(photons / reactionsForPhotons > 0.3 && photonEnergy / photons < 6.0e6, "reactions on Ca-43 emit gamma rays from the TALYS continuum spectrum with a plausible mean energy");
        std::printf("   %ld sampled Be-9 alpha reactions: largest energy balance error %.3g eV\n", n, worst);
        check(n > 5000 && worst < 1.0e-3, "every sampled reaction conserves energy exactly with the Q value and a non-negative local deposit");
    }
    {
        const Built li = build(dir, {{"Li7", 1}});
        const double e0 = 6.0e6;
        const double analytic = [&] {
            const int n = 600;
            double sum = 0.0;
            double last = 0.0;
            double lastE = 0.0;
            for (int i = 1; i <= n; ++i) {
                const double e = e0 * i / n;
                const double v = neutronMacroscopic(*li.reactions, false, e) / ionStoppingPower(*li.ions, 1, kProtonMassEv, e);
                sum += 0.5 * (v + last) * (e - lastE);
                last = v;
                lastE = e;
            }
            return sum;
        }();
        std::uint64_t seed = 5;
        long neutrons = 0;
        const long histories = 600000;
        for (long h = 0; h < histories; ++h) {
            double e = e0;
            Vec3 r{0, 0, 0};
            Vec3 u{0, 0, 1};
            while (e > 0.0) {
                const double sigma = reactionMacroscopic(*li.reactions, false, e);
                const double dReact = sigma > 0.0 ? -std::log(std::max(prn(&seed), 1.0e-300)) / sigma : 1.0e30;
                const ChargedStep s = ionStep(*li.ions, 1, kProtonMassEv, e, r, u, dReact, &seed);
                if (s.stopped) break;
                if (s.length >= dReact) {
                    const ReactionOutcome rx = sampleReaction(*li.reactions, false, e, u, &seed);
                    for (const Ejectile& x : rx.ejectiles)
                        if (x.species == ReactionSpecies::Neutron) ++neutrons;
                    break;
                }
            }
        }
        const double mc = static_cast<double>(neutrons) / histories;
        const double sd = std::sqrt(static_cast<double>(neutrons)) / histories;
        std::printf("   6 MeV protons on Li-7: neutrons per proton, transport %.4e +- %.1e, integral of the same cross sections %.4e (%.1f sigma)\n", mc, sd, analytic, (mc - analytic) / sd);
        check(neutrons > 100 && std::abs(mc - analytic) < 4.0 * sd + 0.02 * analytic, "sampled transport reproduces the integral of the cross sections for 6 MeV protons on Li-7");
    }
    const char* dataEnv = std::getenv("KEFF_TEST_DATA");
    if (dataEnv) {
        NuclearLibrary& lib = NuclearLibrary::instance();
        check(lib.load(QString::fromUtf8(dataEnv)), "nuclear data library loads");
        Project proj;
        proj.title = "Proton on lithium";
        proj.mode = SimMode::SteadyState;
        proj.background = Material{};
        proj.background.components = {{"H1", 100.0}};
        proj.background.density = 1e-12;
        proj.settings.particlesPerBatch = 4000;
        proj.settings.batches = 5;
        proj.settings.inactiveBatches = 0;
        proj.settings.transportIons = true;
        proj.settings.nuclearReactions = true;
        Body cube;
        cube.id = proj.newId();
        cube.kind = BodyKind::Primitive;
        cube.primitive = PrimitiveKind::Cuboid;
        cube.params = {2.0, 2.0, 2.0, 0};
        cube.transform.position = {0, 0, -1.0};
        cube.material.components = {{"Li7", 100.0}};
        cube.material.density = 0.534;
        cube.name = "Lithium";
        proj.bodies.push_back(cube);
        Body src;
        src.id = proj.newId();
        src.kind = BodyKind::PointSource;
        src.name = "Protons";
        src.source.enabled = true;
        src.source.particle = ParticleType::Proton;
        src.source.spectrum = SpectrumType::Monoenergetic;
        src.source.energyMeV = 6.0;
        src.source.intensity = 1.0;
        proj.bodies.push_back(src);
        QString err;
        QStringList warnings;
        auto model = TransportModel::build(proj, TransportOptions{}, &err, &warnings, nullptr);
        check(model != nullptr, "a proton source in lithium builds with nuclear reactions on");
        if (model) {
            RunCallbacks cb;
            const SimulationResults res = runSimulation(proj, *model, cb);
            check(res.ok && res.lostParticles == 0, "the run completes");
            const double e0 = 6.0e6;
            std::printf("   6 MeV proton in Li-7: deposited %.1f keV, escaping %.1f keV, reaction energy %.2f keV per proton\n", res.depositedEnergy.mean * 1e-3, res.leakageEnergy.mean * 1e-3, res.reactionEnergy.mean * 1e-3);
            check(res.reactionEnergy.mean < 0.0, "the reaction energy is negative (endothermic Li-7(p,n))");
            check(std::abs((res.depositedEnergy.mean + res.leakageEnergy.mean) / (e0 + res.reactionEnergy.mean) - 1.0) < 1e-6, "deposited plus escaping energy equals source energy plus reaction energy");
        }
    }
    std::printf("CHARGED REACTION %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
