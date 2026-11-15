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
#include "transport/charged/ElectronPhysics.h"

using namespace keff;
using namespace keff::transport;
using namespace keff::transport::charged;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-86s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

struct Slab {
    double deposit = 0.0;
    double photons = 0.0;
    double transmittedEnergy = 0.0;
    double backscatterEnergy = 0.0;
    long transmitted = 0;
    long backscattered = 0;
    std::vector<double> angles;
    std::vector<double> perEvent;
};

Slab runSlab(const ElectronTables& t, double thickness, double energy, long n, std::uint64_t seed) {
    Slab out;
    struct P {
        Vec3 r, u;
        double e;
        bool pos;
    };
    for (long i = 0; i < n; ++i) {
        std::vector<P> stack{{{0, 0, 0}, {0, 0, 1}, energy, false}};
        double dep = 0.0;
        while (!stack.empty()) {
            P p = stack.back();
            stack.pop_back();
            while (p.e > 0.0) {
                const double dz = p.u.z > 0 ? (thickness - p.r.z) / p.u.z : (p.u.z < 0 ? -p.r.z / p.u.z : 1e30);
                std::vector<ChargedSecondary> sec;
                const ChargedStep s = electronStep(t, p.pos, p.e, p.r, p.u, std::max(dz, 1e-12), &seed, sec);
                dep += s.deposit;
                for (const ChargedSecondary& c : sec) {
                    if (c.kind == ChargedSecondary::Kind::Photon) out.photons += c.energy;
                    else stack.push_back({p.r, c.u, c.energy, c.kind == ChargedSecondary::Kind::Positron});
                }
                if (s.annihilatedAtRest) out.photons += 2.0 * kMassElectronEv;
                if (s.stopped) break;
                if (p.r.z >= thickness - 1e-12 && p.u.z > 0) {
                    out.transmittedEnergy += p.e;
                    ++out.transmitted;
                    out.angles.push_back(std::acos(std::min(1.0, p.u.z)));
                    break;
                }
                if (p.r.z <= 1e-12 && p.u.z < 0) {
                    out.backscatterEnergy += p.e;
                    ++out.backscattered;
                    break;
                }
            }
        }
        out.deposit += dep;
        out.perEvent.push_back(dep);
    }
    return out;
}

std::unique_ptr<ElectronTables> tablesFor(const std::string& dir, const std::vector<std::pair<std::string, double>>& elements, double density, double cutEv, BremsstrahlungGrid& grid,
                                          std::vector<std::unique_ptr<PhotonInteraction>>& keep) {
    std::vector<BremsstrahlungComponent> comps;
    for (const auto& [name, n] : elements) {
        keep.push_back(PhotonInteraction::load(dir + "/" + name + ".h5", name, &grid, 1000.0));
        comps.push_back({keep.back().get(), n});
    }
    return buildElectronTables(comps, density, grid, cutEv, 1000.0, 1000.0);
}

bool readTable(const std::string& file, std::vector<std::pair<double, double>>& rows) {
    QFile f(QString::fromStdString(file));
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QString text = QString::fromUtf8(f.readAll());
    bool first = true;
    for (const QString& line : text.split('\n')) {
        const QStringList parts = line.simplified().split(' ');
        if (parts.size() < 2) continue;
        bool a = false;
        bool b = false;
        const double x = parts[0].toDouble(&a);
        const double y = parts[1].toDouble(&b);
        if (first) {
            first = false;
            if (a && !b) continue;
            if (parts.size() == 1) continue;
        }
        if (a && b) rows.push_back({x, y});
    }
    return !rows.empty();
}

double interp(const std::vector<std::pair<double, double>>& d, double x) {
    if (x <= d.front().first) return d.front().second;
    for (std::size_t i = 1; i < d.size(); ++i)
        if (x <= d[i].first) return d[i - 1].second + (d[i].second - d[i - 1].second) * (x - d[i - 1].first) / (d[i].first - d[i - 1].first);
    return d.back().second;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(charged);
    const char* photonEnv = std::getenv("KEFF_TEST_PHOTON");
    if (!photonEnv) {
        std::printf("KEFF_TEST_PHOTON is not set\n");
        return 1;
    }
    const std::string dir = photonEnv;
    const double nMol = 0.602214076 / 18.01528;
    {
        BremsstrahlungGrid grid;
        std::vector<std::unique_ptr<PhotonInteraction>> keep;
        auto t = tablesFor(dir, {{"H", 2.0 * nMol}, {"O", nMol}}, 1.0, 85108.6, grid, keep);
        auto at = [&](const std::vector<double>& v, double e) { return interpolateLogLog(t->energy, v, e); };
        const ElectronSpecies& s = t->species[0];
        const double e = 1.0e7;
        check(std::abs(at(s.sCollisionFull, e) * 1e-6 / 1.99147 - 1.0) < 0.015, "water 10 MeV collision stopping power within 1.5 percent of Geant4 TestEm0 (1.99147 MeV cm2/g)");
        check(std::abs(at(s.sRadiativeFull, e) * 1e-6 / 0.181698 - 1.0) < 0.01, "water 10 MeV radiative stopping power within 1 percent of Geant4 TestEm0 (0.181698)");
        check(std::abs(at(s.csdaRange, e) / 4.93182 - 1.0) < 0.015, "water 10 MeV CSDA range within 1.5 percent of Geant4 TestEm0 (4.93182 g/cm2)");
        check(std::abs(at(s.sColRestricted, e) * 1e-6 / 1.61327 - 1.0) < 0.02, "water 10 MeV restricted ionisation loss, 85.1 keV cut, within 2 percent of Geant4 (1.61327)");
        check(std::abs(at(s.sigmaDelta, e) / 0.994823 - 1.0) < 0.005, "water 10 MeV delta-ray cross section within 0.5 percent of Geant4 (0.994823 /cm)");
        check(std::abs(t->radiationLength / 36.092 - 1.0) < 0.002, "water radiation length within 0.2 percent of Geant4 (36.092 cm)");
        QFile f(QStringLiteral(":/charged/estar_total.json"));
        check(f.open(QIODevice::ReadOnly), "NIST ESTAR collision table resource opens");
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        const QJsonArray en = o["energy"].toArray();
        const QJsonArray st = o["materials"].toObject()["G4_WATER"].toArray();
        double worst = 0.0;
        double worstE = 0.0;
        int n = 0;
        for (int i = 0; i < en.size(); ++i) {
            const double me = en[i].toDouble();
            if (me < 0.01 || me > 1.0e3) continue;
            const double mine = at(s.sTotal, me * 1e6) * 1e-6;
            const double d = std::abs(mine / st[i].toDouble() - 1.0);
            ++n;
            if (d > worst) {
                worst = d;
                worstE = me;
            }
        }
        std::printf("   total stopping power in water against the NIST ESTAR table in Geant4, %d points 10 keV to 1 GeV: largest deviation %.2f percent at %g MeV\n", n, 100.0 * worst, worstE);
        check(n > 8 && worst < 0.04, "total stopping power in water within 4 percent of the NIST ESTAR table from 10 keV to 1 GeV");
        Slab slab = runSlab(*t, 5.0, 1.0e6, 300, 99);
        const double balance = (slab.deposit + slab.photons + slab.transmittedEnergy + slab.backscatterEnergy) / 300.0 / 1.0e6;
        check(std::abs(balance - 1.0) < 1e-9, "energy is conserved exactly in a 1 MeV electron slab run in water");
        check(slab.transmitted == 0 && slab.backscattered < 30, "a 5 cm water slab stops every 1 MeV primary and backscatters few");
    }
    {
        BremsstrahlungGrid grid;
        std::vector<std::unique_ptr<PhotonInteraction>> keep;
        auto au = tablesFor(dir, {{"Au", 19.32 * 0.602214076 / 196.967}}, 19.32, 1.0e4, grid, keep);
        Slab hanson = runSlab(*au, 19.296e-4, 15.7e6, 150000, 5);
        std::vector<std::pair<double, double>> data;
        check(readTable(":/charged/hanson_19um.ascii", data), "Hanson 15.7 MeV gold foil data (Geant4 TestEm5) read");
        std::vector<double> mine;
        double worstCore = 0.0;
        double worstTail = 0.0;
        double norm = 0.0;
        for (std::size_t i = 0; i < data.size(); ++i) {
            const double c = data[i].first;
            const double lo = i == 0 ? 0.0 : 0.5 * (data[i - 1].first + c);
            const double hi = i + 1 == data.size() ? c + 2.5 : 0.5 * (c + data[i + 1].first);
            long count = 0;
            for (double a : hanson.angles) {
                const double deg = a * 180.0 / kPi;
                if (deg >= lo && deg < hi) ++count;
            }
            const double om = 2.0 * kPi * (std::cos(lo * kPi / 180.0) - std::cos(hi * kPi / 180.0));
            mine.push_back(count / om);
        }
        norm = (mine[0] + mine[1]) / (data[0].second + data[1].second);
        for (std::size_t i = 0; i < data.size(); ++i) {
            const double ratio = mine[i] / norm / data[i].second;
            if (data[i].first <= 5.0) worstCore = std::max(worstCore, std::abs(ratio - 1.0));
            if (data[i].first >= 15.0) worstTail = std::max(worstTail, std::abs(std::log(ratio)));
            std::printf("   Hanson %5.2f deg: data %.3e  KEFF %.3e  ratio %.3f\n", data[i].first, data[i].second, mine[i] / norm, ratio);
        }
        check(worstCore < 0.25, "Hanson foil: angular distribution within 25 percent of the experiment up to 5 degrees");
        check(worstTail < std::log(1.7), "Hanson foil: tail at 15 to 25 degrees within a factor 1.7 of the experiment");

        auto si = tablesFor(dir, {{"Si", 2.33 * 0.602214076 / 28.0855}}, 2.33, 3.0e4, grid, keep);
        Slab berger = runSlab(*si, 530.0e-4, 1.0e6, 100000, 11);
        std::vector<std::pair<double, double>> bd;
        check(readTable(":/charged/berger_530um.ascii", bd), "Berger 1 MeV electron energy deposit data in 530 um silicon read");
        std::vector<double> hist(106, 0.0);
        for (double d : berger.perEvent) {
            const int b = static_cast<int>(d / 1.0e4);
            if (b >= 0 && b < 106) hist[static_cast<std::size_t>(b)] += 1.0;
        }
        double peakMine = 0.0;
        double bestMine = 0.0;
        for (std::size_t b = 10; b < 106; ++b)
            if (hist[b] > bestMine) {
                bestMine = hist[b];
                peakMine = (b + 0.5) * 0.01;
            }
        double peakData = 0.0;
        double bestData = 0.0;
        for (const auto& r : bd)
            if (r.second > bestData) {
                bestData = r.second;
                peakData = r.first;
            }
        std::printf("   Berger: most probable deposit KEFF %.3f MeV, experiment %.3f MeV\n", peakMine, peakData);
        check(std::abs(peakMine - peakData) < 0.015, "Berger silicon spectrum: most probable energy deposit within 15 keV of the experiment");
        const double balance = (berger.deposit + berger.photons + berger.transmittedEnergy + berger.backscatterEnergy) / 100000.0 / 1.0e6;
        check(std::abs(balance - 1.0) < 1e-9, "energy is conserved exactly with delta rays in the silicon slab");
        std::printf("   silicon 530 um, 1 MeV: transmitted %.4f, backscattered %.4f per primary\n", berger.transmitted / 1.0e5, berger.backscattered / 1.0e5);
    }
    const char* dataEnv = std::getenv("KEFF_TEST_DATA");
    if (dataEnv) {
        NuclearLibrary& lib = NuclearLibrary::instance();
        check(lib.load(QString::fromUtf8(dataEnv)), "nuclear data library loads");
        auto build = [&](bool electrons, ParticleType type, double mev, SimulationResults* res, QString* error) {
            Project proj;
            proj.title = "Electron cube";
            proj.mode = SimMode::SteadyState;
            proj.background = Material{};
            proj.background.components = {{"H1", 100.0}};
            proj.background.density = 1e-12;
            proj.settings.particlesPerBatch = 2000;
            proj.settings.batches = 5;
            proj.settings.inactiveBatches = 0;
            proj.settings.transportElectrons = electrons;
            TallyDef heat;
            heat.name = "Heating";
            heat.score = "heating";
            heat.particles = QStringList{QStringLiteral("Photon"), particleName(ParticleType::Electron)};
            heat.resolution = 8;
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
            src.source.spectrum = SpectrumType::Monoenergetic;
            src.source.energyMeV = mev;
            src.source.intensity = 1.0;
            proj.bodies.push_back(src);
            QStringList warnings;
            auto model = TransportModel::build(proj, TransportOptions{}, error, &warnings, nullptr);
            if (!model) return false;
            RunCallbacks cb;
            *res = runSimulation(proj, *model, cb);
            return res->ok;
        };
        SimulationResults res;
        QString err;
        check(build(true, ParticleType::Electron, 2.0, &res, &err), "an electron source in a water cube runs with Transport electrons on");
        if (res.ok) {
            double deposited = 0.0;
            bool hasElectron = false;
            for (const TallyResult& h : res.tallies) {
                const double hv = (h.hi.x - h.lo.x) / h.nx * (h.hi.y - h.lo.y) / h.ny * (h.hi.z - h.lo.z) / h.nz;
                for (double m : h.mean) deposited += m * hv;
                if (h.particle == particleName(ParticleType::Electron)) hasElectron = true;
            }
            std::printf("   2 MeV electron at the centre of a 2 cm water cube: deposited %.1f keV (tallies, photon and electron), %.1f keV (total), leaked energy %.1f keV\n", deposited * 1e-3, res.depositedEnergy.mean * 1e-3, res.leakageEnergy.mean * 1e-3);
            check(hasElectron, "an electron result is labelled with the program particle name");
            check(std::abs(deposited / res.depositedEnergy.mean - 1.0) < 1e-6, "the photon and electron deposition tallies together equal the total deposited energy");
            check(std::abs((res.depositedEnergy.mean + res.leakageEnergy.mean) / 2.0e6 - 1.0) < 1e-6, "deposited plus escaping energy equals the source energy");
            check(res.lostParticles == 0, "no lost particles");
        }
        SimulationResults a, b;
        check(build(true, ParticleType::Photon, 1.0, &a, &err) && build(false, ParticleType::Photon, 1.0, &b, &err), "photon runs with and without electron transport complete");
        if (a.ok && b.ok) {
            std::printf("   1 MeV photons, 2 cm water cube, deposited energy per photon: electrons transported %.1f keV, local %.1f keV\n", a.depositedEnergy.mean * 1e-3, b.depositedEnergy.mean * 1e-3);
            check(std::abs((a.depositedEnergy.mean + a.leakageEnergy.mean) / 1.0e6 - 1.0) < 1e-6, "photon energy balance holds with electron transport");
            check(std::abs(a.depositedEnergy.mean / b.depositedEnergy.mean - 1.0) < 0.1, "electron transport changes the deposited photon energy by less than 10 percent in a 2 cm cube");
        }
    }
    std::printf("CHARGED ELECTRON %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
