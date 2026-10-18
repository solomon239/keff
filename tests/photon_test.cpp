#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include <QCoreApplication>
#include <QFile>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Bremsstrahlung.h"
#include "transport/PhotonData.h"
#include "transport/Rng.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-78s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

bool near(double a, double b, double rel) { return std::abs(a - b) <= rel * std::max(std::abs(a), std::abs(b)); }

struct Stat {
    double sum = 0.0, sum2 = 0.0;
    long n = 0;
    void add(double x) {
        sum += x;
        sum2 += x * x;
        ++n;
    }
    double mean() const { return sum / static_cast<double>(n); }
    double error() const { const double m = mean(); return std::sqrt(std::max(sum2 / static_cast<double>(n) - m * m, 0.0) / static_cast<double>(n)); }
};

double kleinNishinaMeanRatio(double alpha) {
    const int n = 200000;
    double num = 0.0, den = 0.0;
    for (int i = 0; i < n; ++i) {
        const double mu = -1.0 + 2.0 * (i + 0.5) / n;
        const double r = 1.0 / (1.0 + alpha * (1.0 - mu));
        const double w = r * r * (r + 1.0 / r - 1.0 + mu * mu);
        num += r * w;
        den += w;
    }
    return num / den;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const char* env = std::getenv("KEFF_TEST_PHOTON");
    if (!env) {
        std::printf("KEFF_TEST_PHOTON not set: skipping photon tests\n");
        return 0;
    }
    const std::string dir = env;
    auto pb = PhotonInteraction::load(dir + "/Pb.h5", "Pb");
    auto h = PhotonInteraction::load(dir + "/H.h5", "H");
    check(pb->Z == 82 && h->Z == 1, "atomic numbers are read");
    check(pb->shellCount() == 24, "Pb has 24 subshells");

    struct Ref { double e, coh, inc, pe, pp; };
    const Ref pbRef[] = {{1e4, 1474.6519999999998, 15.733999999999998, 43195.95785263938, 0.0},
                         {1e5, 65.03007001472233, 34.39099999999999, 1808.347621477222, 0.0},
                         {1e6, 0.9148455103326016, 17.158999999999995, 6.228996320376964, 0.0},
                         {1e7, 0.009330384536043667, 4.1764, 0.17905082324355087, 12.724270000000002}};
    bool xsOk = true;
    for (const Ref& r : pbRef) {
        PhotonXs xs;
        pb->calculateXs(r.e, xs);
        xsOk &= near(xs.coherent, r.coh, 1e-9) && near(xs.incoherent, r.inc, 1e-9) && near(xs.photoelectric, r.pe, 1e-9) &&
                (r.pp == 0.0 ? xs.pairProduction < 1e-30 : near(xs.pairProduction, r.pp, 1e-9));
    }
    check(xsOk, "Pb coherent, incoherent, photoelectric and pair cross sections equal independent numpy values");
    PhotonXs xh;
    h->calculateXs(1e6, xh);
    check(near(xh.incoherent, 0.2111, 1e-9) && near(xh.total, 0.21110462801227217, 1e-9), "H cross sections at 1 MeV equal independent numpy values");
    PhotonXs lo;
    pb->calculateXs(1.0e3, lo);
    PhotonXs hi;
    pb->calculateXs(1.0e11, hi);
    check(std::isfinite(lo.total) && std::isfinite(hi.total) && lo.total > 0.0, "cross sections stay finite at the ends of the energy grid");

    std::uint64_t seed = initSeed(5, 1);
    for (double alpha : {2.0, 20.0}) {
        Stat s;
        for (int i = 0; i < 600000; ++i) s.add(kleinNishina(alpha, &seed).first / alpha);
        const double expect = kleinNishinaMeanRatio(alpha);
        std::printf("   Klein-Nishina alpha=%g: sampled %.5f +- %.5f, integral %.5f\n", alpha, s.mean(), s.error(), expect);
        check(std::abs(s.mean() - expect) < 4.0 * s.error(), alpha < 3.0 ? "Klein-Nishina rejection branch matches numerical integral" : "Klein-Nishina high-energy branch matches numerical integral");
    }
    {
        bool consistent = true;
        for (int i = 0; i < 100000; ++i) {
            const std::pair<double, double> kn = kleinNishina(2.0, &seed);
            consistent &= std::abs(kn.second - (1.0 + 1.0 / 2.0 - 1.0 / kn.first)) < 1e-9 && std::abs(kn.second) <= 1.0 + 1e-12;
        }
        check(consistent, "Klein-Nishina outgoing energy and cosine satisfy Compton kinematics");
    }

    {
        const double alpha = 2.0e5 / kMassElectronEv;
        bool bounded = true;
        Stat withDoppler, without;
        for (int i = 0; i < 200000; ++i) {
            double ao, mu;
            int shell;
            pb->comptonScatter(alpha, true, ao, mu, shell, &seed);
            const double eo = ao * kMassElectronEv;
            bounded &= shell >= 0 && eo > 0.0 && eo <= 2.0e5 - pb->comptonBindingEnergy(shell) + 1e-6 && std::abs(mu) <= 1.0;
            withDoppler.add(eo);
            pb->comptonScatter(alpha, false, ao, mu, shell, &seed);
            without.add(ao * kMassElectronEv);
        }
        std::printf("   Pb Compton at 200 keV: mean outgoing energy %.1f +- %.1f eV with Doppler, %.1f +- %.1f eV without\n", withDoppler.mean(), withDoppler.error(), without.mean(), without.error());
        check(bounded, "Doppler-broadened Compton energies respect the binding energy limit");
        check(std::abs(withDoppler.mean() - 154704.76) < 4.0 * std::hypot(withDoppler.error(), 11.51), "Pb Doppler-mode mean outgoing energy at 200 keV equals the OpenMC sampler (154704.8 eV)");
        check(std::abs(without.mean() - 154751.11) < 4.0 * std::hypot(without.error(), 11.02), "Pb free-electron mean outgoing energy at 200 keV equals the OpenMC sampler (154751.1 eV)");
        Stat pb1Doppler, pb1Free;
        const double alpha1 = 1.0e6 / kMassElectronEv;
        for (int i = 0; i < 400000; ++i) {
            double ao, mu;
            int shell;
            pb->comptonScatter(alpha1, true, ao, mu, shell, &seed);
            pb1Doppler.add(ao * kMassElectronEv);
            pb->comptonScatter(alpha1, false, ao, mu, shell, &seed);
            pb1Free.add(ao * kMassElectronEv);
        }
        std::printf("   Pb Compton at 1 MeV: %.1f +- %.1f eV with Doppler, %.1f +- %.1f eV without\n", pb1Doppler.mean(), pb1Doppler.error(), pb1Free.mean(), pb1Free.error());
        check(std::abs(pb1Doppler.mean() - 559113.65) < 4.0 * std::hypot(pb1Doppler.error(), 100.49), "Pb Doppler-mode mean outgoing energy at 1 MeV equals the OpenMC sampler (559113.7 eV)");
        check(std::abs(pb1Free.mean() - 556534.99) < 4.0 * std::hypot(pb1Free.error(), 100.24), "Pb free-electron mean outgoing energy at 1 MeV equals the OpenMC sampler (556535.0 eV)");
        Stat hDoppler, hFree;
        const double alphaH = 1.0e6 / kMassElectronEv;
        for (int i = 0; i < 300000; ++i) {
            double ao, mu;
            int shell;
            h->comptonScatter(alphaH, true, ao, mu, shell, &seed);
            hDoppler.add(ao * kMassElectronEv);
            h->comptonScatter(alphaH, false, ao, mu, shell, &seed);
            hFree.add(ao * kMassElectronEv);
        }
        std::printf("   H Compton at 1 MeV: %.1f +- %.1f eV with Doppler, %.1f +- %.1f eV without\n", hDoppler.mean(), hDoppler.error(), hFree.mean(), hFree.error());
        check(std::abs(hDoppler.mean() - hFree.mean()) < 4.0 * std::hypot(hDoppler.error(), hFree.error()), "hydrogen Doppler and free-electron means agree at 1 MeV, as in the OpenMC sampler");
    }

    {
        Stat mu, forward;
        bool range = true;
        const double alpha = 1.0e5 / kMassElectronEv;
        for (int i = 0; i < 200000; ++i) {
            const double m = pb->rayleighScatter(alpha, &seed);
            range &= std::abs(m) <= 1.0;
            mu.add(m);
        }
        std::printf("   Pb Rayleigh at 100 keV: mean cosine %.4f +- %.4f\n", mu.mean(), mu.error());
        check(range, "Rayleigh cosines lie in [-1, 1]");
        check(mu.mean() > 0.8, "Rayleigh scattering by Pb at 100 keV is strongly forward peaked");
    }

    {
        bool conserved = true, range = true;
        const double e0 = 1.0e7;
        const double alpha = e0 / kMassElectronEv;
        Stat share;
        for (int i = 0; i < 100000; ++i) {
            double ee, ep, me, mp;
            pb->pairProduction(alpha, ee, ep, me, mp, &seed);
            conserved &= std::abs(ee + ep - (e0 - 2.0 * kMassElectronEv)) < 1e-3;
            range &= ee > 0.0 && ep > 0.0 && std::abs(me) <= 1.0 && std::abs(mp) <= 1.0;
            share.add(ee / (ee + ep));
        }
        std::printf("   Pb pair production at 10 MeV: mean electron energy fraction %.4f +- %.4f\n", share.mean(), share.error());
        check(conserved, "pair production shares exactly E - 2 m c^2 between electron and positron");
        check(range, "pair production energies are positive and cosines lie in [-1, 1]");
        check(std::abs(share.mean() - 0.5) < 4.0 * share.error() + 0.005, "electron and positron share the energy symmetrically on average");
    }

    {
        std::vector<RelaxationEvent> events;
        double minSum = 1e30, maxSum = 0.0;
        for (int i = 0; i < 20000; ++i) {
            events.clear();
            pb->atomicRelaxation(0, 1.0e6, 0.0, &seed, events);
            double sum = 0.0;
            for (const RelaxationEvent& e : events) sum += e.energy;
            minSum = std::min(minSum, sum);
            maxSum = std::max(maxSum, sum);
        }
        const double eK = pb->shellBindingEnergy(0);
        std::printf("   Pb K-shell vacancy: released energy between %.0f and %.0f eV (K binding energy %.0f eV)\n", minSum, maxSum, eK);
        check(maxSum <= eK * 1.0001, "atomic relaxation never releases more than the K binding energy");
        check(minSum > 0.9 * eK, "atomic relaxation releases nearly all of the K binding energy");
        events.clear();
        pb->atomicRelaxation(0, 1.0e4, 0.0, &seed, events);
        check(events.empty(), "no relaxation when the photon energy is below the binding energy");
    }

    const char* dataEnv = std::getenv("KEFF_TEST_DATA");
    if (dataEnv) {
        NuclearLibrary& lib = NuclearLibrary::instance();
        check(lib.load(QString::fromUtf8(dataEnv)), "nuclear data library with photon entries loads");
        check(lib.hasPhotonElement(QStringLiteral("Pb")) && !QFile::exists(lib.neutronPath(QStringLiteral("Pb208"))), "the Pb photon file is present and the Pb208 neutron file is absent on disk");
        auto runCube = [&](const char* isotope, double density, double half, double energyEv, double* lengthPerSource, double* leakage, QString* message, double* balance = nullptr) {
            Project proj;
            proj.title = "Photon cube";
            proj.mode = SimMode::SteadyState;
            proj.background = Material{};
            proj.background.components = {{"H1", 100.0}};
            proj.background.density = 1e-12;
            proj.settings.particlesPerBatch = 20000;
            proj.settings.batches = 5;
            proj.settings.inactiveBatches = 0;
            TallyDef t;
            t.name = "Photon flux";
            t.score = "flux";
            t.particles = QStringList{QStringLiteral("Photon")};
            t.resolution = 8;
            proj.tallies.append(t);
            TallyDef heat;
            heat.name = "Photon heating";
            heat.score = "heating";
            heat.particles = QStringList{QStringLiteral("Photon")};
            heat.resolution = 8;
            proj.tallies.append(heat);
            Body cube;
            cube.id = proj.newId();
            cube.kind = BodyKind::Primitive;
            cube.primitive = PrimitiveKind::Cuboid;
            cube.params = {2.0 * half, 2.0 * half, 2.0 * half, 0};
            cube.transform.position = {0, 0, -half};
            cube.material.components = {{QString::fromUtf8(isotope), 100.0}};
            cube.material.density = density;
            cube.name = "Cube";
            proj.bodies.push_back(cube);
            Body src;
            src.id = proj.newId();
            src.kind = BodyKind::PointSource;
            src.name = "Source";
            src.source.enabled = true;
            src.source.particle = ParticleType::Photon;
            src.source.spectrum = SpectrumType::Monoenergetic;
            src.source.energyMeV = energyEv * 1e-6;
            src.source.intensity = 1.0;
            proj.bodies.push_back(src);
            QStringList warnings;
            auto model = TransportModel::build(proj, TransportOptions{}, message, &warnings, nullptr);
            if (!model) return false;
            RunCallbacks cb;
            const SimulationResults res = runSimulation(proj, *model, cb);
            if (!res.ok || res.lostParticles != 0) return false;
            const TallyResult& r = res.tallies[0];
            const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
            double sum = 0.0;
            for (double m : r.mean) sum += m * voxel;
            *lengthPerSource = sum;
            *leakage = res.leakage.mean;
            if (balance) {
                const TallyResult& h = res.tallies[1];
                const double hv = (h.hi.x - h.lo.x) / h.nx * (h.hi.y - h.lo.y) / h.ny * (h.hi.z - h.lo.z) / h.nz;
                double deposited = 0.0;
                for (double m : h.mean) deposited += m * hv;
                *balance = (deposited + res.leakageEnergy.mean) / energyEv - 1.0;
            }
            return true;
        };
        {
            Project proj;
            proj.mode = SimMode::SteadyState;
            proj.settings.bremsstrahlung = true;
            proj.background = Material{};
            proj.background.components = {{"H1", 100.0}};
            proj.background.density = 1e-12;
            Body cube;
            cube.id = proj.newId();
            cube.kind = BodyKind::Primitive;
            cube.primitive = PrimitiveKind::Cuboid;
            cube.params = {2.0, 2.0, 2.0, 0};
            cube.transform.position = {0, 0, -1};
            cube.material.components = {{"U238", 100.0}};
            cube.material.density = 19.0;
            proj.bodies.push_back(cube);
            Body src;
            src.id = proj.newId();
            src.kind = BodyKind::PointSource;
            src.source.enabled = true;
            src.source.particle = ParticleType::Photon;
            src.source.spectrum = SpectrumType::Monoenergetic;
            src.source.energyMeV = 1.0;
            proj.bodies.push_back(src);
            QString error;
            QStringList warnings;
            auto model = TransportModel::build(proj, TransportOptions{}, &error, &warnings, nullptr);
            check(model && model->bremsstrahlung && model->bremsGrid.energy.size() == 200 && model->bremsGrid.photonEnergy.size() == 30, "bremsstrahlung grids are read from the photon data (200 electron and 30 photon energies)");
            if (model) {
                const TransportMaterial* u = nullptr;
                for (const TransportMaterial& m : model->materials)
                    if (m.massDensity > 1.0) u = &m;
                const std::size_t n = model->bremsGrid.energy.size();
                struct Ref { std::size_t j; double yield, positronYield, cdf, pdf; };
                const Ref refs[] = {{1, -18.8380606, -23.59499881, 0.0, 4.583493229e-08},
                                    {20, -7.284628696, -10.6758305, 0.0006859912387, 7.997411743e-07},
                                    {60, -2.872573329, -4.798432749, 0.05655306492, 1.733459289e-05},
                                    {100, 0.4212699876, -0.4936627057, 1.523895023, 0.0003021202524},
                                    {150, 3.14046451, 2.948031425, 23.11459799, 0.002986416989},
                                    {199, 4.327688258, 4.270189673, 75.76892023, 0.007621459324}};
                bool tablesOk = u && u->ttb;
                for (const Ref& r : refs) {
                    if (!tablesOk) break;
                    tablesOk &= near(u->ttb->electron.yield[r.j], r.yield, 1e-7) && near(u->ttb->positron.yield[r.j], r.positronYield, 1e-7) &&
                                (r.cdf == 0.0 ? u->ttb->electron.cdf[r.j * n + r.j - 1] == 0.0 : near(u->ttb->electron.cdf[r.j * n + r.j - 1], r.cdf, 1e-7)) &&
                                near(u->ttb->electron.pdf[r.j * n], r.pdf, 1e-7);
                }
                check(tablesOk, "uranium bremsstrahlung yield, cdf and pdf tables equal the OpenMC values (7 digits)");
                if (u && u->ttb) {
                    std::uint64_t sd = initSeed(55, 2);
                    std::vector<double> photons;
                    double total = 0.0;
                    long count = 0;
                    bool bounded = true;
                    for (int i = 0; i < 20000; ++i) {
                        photons.clear();
                        thickTargetBremsstrahlung(*u->ttb, model->bremsGrid, false, 1.0e6, 1000.0, &sd, photons);
                        double sum = 0.0;
                        for (double w : photons) sum += w;
                        bounded &= sum <= 1.0e6 + 1e-6;
                        total += sum;
                        count += static_cast<long>(photons.size());
                    }
                    std::printf("   1 MeV electron in U: %.4f photons, %.1f keV radiated on average\n", static_cast<double>(count) / 20000.0, total / 20000.0 * 1e-3);
                    check(bounded, "radiated energy never exceeds the electron energy");
                    check(total / 20000.0 > 0.0 && total / 20000.0 < 0.3 * 1.0e6, "radiation yield of a 1 MeV electron in uranium is a few percent of its energy");
                }
            }
        }
        {
            auto timeOfFlight = [&](bool photon, double energyEv, double speed, const char* label) {
                const double half = 5.0;
                const double firstFace = half / speed;
                Project proj;
                proj.mode = SimMode::Transient;
                proj.background = Material{};
                proj.background.components = {{"H1", 100.0}};
                proj.background.density = 1e-12;
                proj.settings.particlesPerBatch = 4000;
                proj.settings.batches = 2;
                proj.settings.inactiveBatches = 0;
                proj.settings.startTime = 0.0;
                proj.settings.endTime = 0.8 * firstFace;
                proj.settings.timeSteps = 4;
                TallyDef t;
                t.name = "flux";
                t.score = "flux";
                t.particles = QStringList{photon ? QStringLiteral("Photon") : QStringLiteral("Neutron")};
                t.resolution = 8;
                proj.tallies.append(t);
                Body cube;
                cube.id = proj.newId();
                cube.kind = BodyKind::Primitive;
                cube.primitive = PrimitiveKind::Cuboid;
                cube.params = {2.0 * half, 2.0 * half, 2.0 * half, 0};
                cube.transform.position = {0, 0, -half};
                cube.material.components = {{"H1", 100.0}};
                cube.material.density = 1e-9;
                proj.bodies.push_back(cube);
                Body src;
                src.id = proj.newId();
                src.kind = BodyKind::PointSource;
                src.source.enabled = true;
                src.source.particle = photon ? ParticleType::Photon : ParticleType::Neutron;
                src.source.spectrum = SpectrumType::Monoenergetic;
                src.source.energyMeV = energyEv * 1e-6;
                src.source.intensity = 1.0;
                src.source.timed = true;
                src.source.startTime = 0.0;
                src.source.stopTime = 1e-3 * firstFace;
                proj.bodies.push_back(src);
                QString err;
                QStringList warn;
                auto model = TransportModel::build(proj, TransportOptions{}, &err, &warn, nullptr);
                bool ok = static_cast<bool>(model);
                double worst = 1.0;
                if (ok) {
                    RunCallbacks cb;
                    const SimulationResults res = runSimulation(proj, *model, cb);
                    ok = res.ok && res.tallies.size() == 1 && res.tallies[0].nt == 4;
                    if (ok) {
                        const TallyResult& r = res.tallies[0];
                        const std::size_t layer = static_cast<std::size_t>(r.nx) * static_cast<std::size_t>(r.ny) * static_cast<std::size_t>(r.nz);
                        const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
                        const double binWidth = 0.8 * firstFace / 4.0;
                        worst = 0.0;
                        for (int k = 0; k < 4; ++k) {
                            double sum = 0.0;
                            for (std::size_t i = 0; i < layer; ++i) sum += r.mean[static_cast<std::size_t>(k) * layer + i] * voxel;
                            const double window = 1e-3 * firstFace;
                            const double expected = speed * (k == 0 ? binWidth - 0.5 * window : binWidth);
                            worst = std::max(worst, std::abs(sum / expected - 1.0));
                        }
                    }
                }
                std::printf("   %s: largest relative deviation of the track length per time bin from speed times the time inside the bin = %.2e\n", label, worst);
                return ok && worst < 2e-4;
            };
            const double c = 2.99792458e10;
            const double mn = 939.56542052e6;
            const double e = 1.0e6;
            check(timeOfFlight(true, 1.0e6, c, "1 MeV photons"), "photon track length per time bin equals c times the time spent in the bin before any face is reached");
            check(timeOfFlight(false, e, c * std::sqrt(e * (e + 2.0 * mn)) / (e + mn), "1 MeV neutrons"), "neutron track length per time bin equals the relativistic speed times the time spent in the bin");
        }
        double length = 0.0, leak = 0.0;
        QString message;
        const bool ok = runCube("Pb208", 1e-9, 5.0, 1.0e6, &length, &leak, &message);
        std::printf("   near-vacuum cube: track length %.4f cm per photon, leakage %.4f %s\n", length, leak, message.toUtf8().constData());
        check(ok, "a photon-only model of Pb208 builds and runs without Pb neutron data");
        Stat dist;
        std::uint64_t seed2 = initSeed(31, 4);
        for (int i = 0; i < 2000000; ++i) {
            const double ux = std::abs(2.0 * prn(&seed2) - 1.0);
            const double phi = 2.0 * 3.14159265358979323846 * prn(&seed2);
            const double s = std::sqrt(1.0 - ux * ux);
            dist.add(1.0 / std::max({ux, std::abs(s * std::cos(phi)), std::abs(s * std::sin(phi))}));
        }
        std::printf("   mean distance from the centre of a cube to its faces: %.5f +- %.5f half-widths\n", dist.mean(), dist.error());
        check(ok && std::abs(length / 5.0 - dist.mean()) < 4.0 * dist.error() + 0.002, "photon track length in vacuum equals the mean centre-to-face distance of the cube");
        check(ok && near(leak, 1.0, 1e-3), "all photons leave a near-vacuum cube");
        double pbLength = 0.0, pbLeak = 0.0;
        QString pbMessage;
        double pbBalance = 1.0;
        const bool pbOk = runCube("Pb208", 11.34, 0.5, 1.0e6, &pbLength, &pbLeak, &pbMessage, &pbBalance);
        std::printf("   lead cube at 1 MeV: deposited plus leaked energy over source energy minus one = %.3e\n", pbBalance);
        check(pbOk && std::abs(pbBalance) < 1e-9, "deposited energy plus leaked energy equals the source energy (lead cube, bremsstrahlung on)");
        check(pbOk && pbLeak > 0.0, "the lead cube heating tally is scored and the run is not empty");
        check(pbOk && pbLeak > 0.0 && pbLeak < 1.5, "a lead cube at 1 MeV runs and returns a finite leakage");
    }

    std::printf("PHOTON %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures;
}
