#include <QCoreApplication>
#include <QFile>
#include <QTemporaryFile>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "data/DecayData.h"
#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/DecaySource.h"
#include "transport/NuclideData.h"
#include "transport/Rng.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-96s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

const char* kSmallChain = R"(<?xml version="1.0"?>
<depletion_chain>
  <nuclide name="Xa" half_life="100.0" decay_energy="1.0">
    <decay type="beta-" target="Xb" branching_ratio="0.7"/>
    <decay type="alpha" target="Xd" branching_ratio="0.3"/>
    <source type="discrete" particle="photon"><parameters>1.0e6 2.0e5 0.0069314718 0.0034657359</parameters></source>
  </nuclide>
  <nuclide name="Xb" half_life="30.0" decay_energy="1.0">
    <decay type="beta-" target="Xc" branching_ratio="1.0"/>
    <source type="discrete" particle="photon"><parameters>1.0e6 0.0115524530</parameters></source>
  </nuclide>
  <nuclide name="Xc"/>
  <nuclide name="Xd"/>
</depletion_chain>
)";

double bateman(double t, double l1, double l2, double br, double n0) {
    return br * l1 * n0 / (l2 - l1) * (std::exp(-l1 * t) - std::exp(-l2 * t));
}

Project pulsedCube(const char* nuclide, bool follow, int steps, double tEnd, long long particles, int batches) {
    Project p;
    p.title = "Decay";
    p.mode = SimMode::Transient;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = particles;
    p.settings.batches = batches;
    p.settings.inactiveBatches = 0;
    p.settings.startTime = 0.0;
    p.settings.endTime = tEnd;
    p.settings.timeSteps = steps;
    p.settings.includeDecay = follow;
    p.settings.seed = 5;
    Body cube;
    cube.id = p.newId();
    cube.kind = BodyKind::Primitive;
    cube.primitive = PrimitiveKind::Cuboid;
    cube.params = {20.0, 20.0, 20.0, 0};
    cube.transform.position = {0.0, 0.0, -10.0};
    cube.material.components = {{"Pb208", 100.0}};
    cube.material.density = 1e-9;
    cube.name = "Box";
    p.bodies.push_back(cube);
    Body src;
    src.id = p.newId();
    src.kind = BodyKind::PointSource;
    src.name = "Emitter";
    src.source.enabled = true;
    src.source.particle = ParticleType::Photon;
    src.source.spectrum = SpectrumType::Emission;
    src.source.emissionNuclide = QString::fromUtf8(nuclide);
    src.source.intensity = 1.0e6;
    p.bodies.push_back(src);
    TallyDef t;
    t.name = "Flux";
    t.score = "flux";
    t.particles = {"Photon"};
    t.resolution = 8;
    p.tallies.append(t);
    return p;
}

std::vector<double> stepIntegrals(const TallyResult& t) {
    const std::size_t voxels = static_cast<std::size_t>(t.nx) * t.ny * t.nz;
    const std::size_t layer = voxels * static_cast<std::size_t>(t.slotCount());
    const std::size_t slot = static_cast<std::size_t>(t.ne > 1 ? t.ne : 0) * voxels;
    const double voxel = (t.hi.x - t.lo.x) / t.nx * (t.hi.y - t.lo.y) / t.ny * (t.hi.z - t.lo.z) / t.nz;
    std::vector<double> out(static_cast<std::size_t>(t.nt), 0.0);
    for (int k = 0; k < t.nt; ++k)
        for (std::size_t i = 0; i < voxels; ++i) out[static_cast<std::size_t>(k)] += t.mean[static_cast<std::size_t>(k) * layer + slot + i] * voxel;
    return out;
}

bool run(const Project& p, SimulationResults* out, QString* message) {
    QStringList warnings;
    auto model = TransportModel::build(p, TransportOptions{}, message, &warnings, nullptr);
    if (!model) return false;
    RunCallbacks cb;
    *out = runSimulation(p, *model, cb);
    if (!out->ok) *message = out->error;
    return out->ok;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    QTemporaryFile file;
    file.setFileTemplate(QStringLiteral("chainXXXXXX.xml"));
    file.open();
    file.write(kSmallChain);
    file.flush();
    QString error;
    DecayLibrary& lib = DecayLibrary::instance();
    check(lib.load(file.fileName(), &error), "hand-written chain file is read");
    check(lib.size() == 4, "four nuclides read");
    const DecayNuclide* xa = lib.find("Xa");
    check(xa && xa->modes.size() == 2 && std::abs(xa->modes[0].branching - 0.7) < 1e-15 && xa->halfLife == 100.0, "half-life and branching ratios read");
    check(xa && xa->spectrum("photon") && xa->spectrum("photon")->x.size() == 2, "photon lines read");
    check(xa && std::abs(xa->yieldPerDecay("photon") - 1.5) < 1e-6, "yield per decay equals the sum of the line intensities divided by the decay constant (1.5)");

    const DecayChain chain = DecayChain::build(lib, "Xa");
    check(chain.names.size() == 4, "chain of Xa reaches Xb, Xc and Xd");
    const double la = std::log(2.0) / 100.0, lb = std::log(2.0) / 30.0;
    const int ia = chain.indexOf("Xa"), ib = chain.indexOf("Xb"), ic = chain.indexOf("Xc"), id = chain.indexOf("Xd");
    double worst = 0.0;
    for (const double t : {1.0, 10.0, 100.0, 333.0, 1000.0, 1.0e5}) {
        std::vector<double> n0(chain.names.size(), 0.0);
        n0[static_cast<std::size_t>(ia)] = 1.0e6;
        const std::vector<double> n = chain.evolve(n0, t);
        const double a = 1.0e6 * std::exp(-la * t);
        const double b = bateman(t, la, lb, 0.7, 1.0e6);
        const double d = 0.3 * 1.0e6 * (1.0 - std::exp(-la * t));
        const double c = 1.0e6 - a - b - d;
        worst = std::max({worst, std::abs(n[static_cast<std::size_t>(ia)] - a) / 1.0e6, std::abs(n[static_cast<std::size_t>(ib)] - b) / 1.0e6,
                          std::abs(n[static_cast<std::size_t>(id)] - d) / 1.0e6, std::abs(n[static_cast<std::size_t>(ic)] - c) / 1.0e6});
    }
    std::printf("largest deviation of CRAM from the analytic Bateman solution (fraction of initial atoms): %.3e\n", worst);
    check(worst < 1e-12, "CRAM matches the analytic Bateman solution at six times from 1 s to 1e5 s");

    {
        std::vector<double> n0(chain.names.size(), 0.0);
        n0[static_cast<std::size_t>(ia)] = 1.0;
        const std::vector<double> n = chain.evolve(n0, 0.0);
        check(n[static_cast<std::size_t>(ia)] == 1.0, "zero elapsed time returns the initial inventory");
    }

    SourceDef def;
    def.particle = ParticleType::Photon;
    def.emissionNuclide = "Xa";
    def.intensity = 1.0e6;
    EmissionTimeline timeline;
    check(EmissionTimeline::build(def, 0.0, 0.0, 200.0, true, {}, &timeline, &error), "emission timeline with decay following is built");
    const double na0 = 1.0e6 / la;
    double worstRate = 0.0;
    for (const double t : {0.0, 5.0, 20.0, 80.0, 150.0, 200.0}) {
        const double a = na0 * std::exp(-la * t);
        const double b = bateman(t, la, lb, 0.7, na0);
        const double expected = a * 0.0069314718 + a * 0.0034657359 + b * 0.0115524530;
        worstRate = std::max(worstRate, std::abs(timeline.rateAt(t) - expected) / expected);
    }
    std::printf("largest relative deviation of the emission rate from the analytic value: %.3e\n", worstRate);
    check(worstRate < 2e-4, "photon emission rate in time equals the analytic Bateman prediction (interpolation error only)");
    double exactTotal = 0.0;
    {
        const int n = 20000;
        const double h = 200.0 / n;
        for (int i = 0; i < n; ++i) {
            const double t = (i + 0.5) * h;
            const double a = na0 * std::exp(-la * t);
            exactTotal += (a * 0.0103972077 + bateman(t, la, lb, 0.7, na0) * 0.0115524530) * h;
        }
    }
    check(std::abs(timeline.total() - exactTotal) / exactTotal < 2e-4, "total photons emitted in the window equals the analytic integral");

    std::uint64_t seed = initSeed(3, 99);
    double sumT = 0.0, sumT2 = 0.0;
    std::map<int, long> lineCount;
    const long samples = 400000;
    for (long i = 0; i < samples; ++i) {
        const double t = timeline.sampleTime(prn(&seed));
        sumT += t;
        sumT2 += t * t;
        const double e = timeline.sampleEnergy(t, &seed);
        ++lineCount[static_cast<int>(e / 1e3)];
    }
    double meanExact = 0.0, norm = 0.0;
    {
        const int n = 20000;
        const double h = 200.0 / n;
        for (int i = 0; i < n; ++i) {
            const double t = (i + 0.5) * h;
            const double a = na0 * std::exp(-la * t);
            const double r = a * 0.0103972077 + bateman(t, la, lb, 0.7, na0) * 0.0115524530;
            meanExact += t * r * h;
            norm += r * h;
        }
        meanExact /= norm;
    }
    const double mean = sumT / samples;
    const double sigma = std::sqrt((sumT2 / samples - mean * mean) / samples);
    std::printf("mean emission time: sampled %.4f +- %.4f, analytic %.4f (%.2f sigma)\n", mean, sigma, meanExact, (mean - meanExact) / sigma);
    check(std::abs(mean - meanExact) < 4.0 * sigma, "sampled emission times follow the decaying rate");
    const double fracLow = static_cast<double>(lineCount[200]) / samples;
    double expectedLow = 0.0;
    {
        const int n = 20000;
        const double h = 200.0 / n;
        for (int i = 0; i < n; ++i) {
            const double t = (i + 0.5) * h;
            expectedLow += na0 * std::exp(-la * t) * 0.0034657359 * h;
        }
        expectedLow /= norm;
    }
    const double sigmaLow = std::sqrt(expectedLow * (1.0 - expectedLow) / samples);
    std::printf("fraction of 200 keV lines: sampled %.5f, analytic %.5f (%.2f sigma)\n", fracLow, expectedLow, (fracLow - expectedLow) / sigmaLow);
    check(std::abs(fracLow - expectedLow) < 4.0 * sigmaLow, "line selection follows the line intensities");

    {
        EmissionTimeline fixed;
        check(EmissionTimeline::build(def, 0.0, 0.0, 200.0, false, {}, &fixed, &error), "timeline without decay following is built");
        const double expected = 1.0e6 * 1.5 * 200.0 * 0.0 + 1.0e6 * (0.0069314718 + 0.0034657359) / la * 200.0;
        check(std::abs(fixed.total() - expected) / expected < 1e-12, "without decay following the emission is constant (activity times yield times time)");
        check(fixed.members().size() == 1, "without decay following only the source nuclide emits");
    }

    const QByteArray data = qgetenv("KEFF_TEST_DATA");
    if (!data.isEmpty() && NuclearLibrary::instance().load(QString::fromUtf8(data))) {
        {
            const int steps = 10;
            const double tEnd = 200.0;
            SimulationResults r;
            Project p = pulsedCube("Xa", true, steps, tEnd, 20000, 5);
            if (!run(p, &r, &error)) {
                check(false, "transient run with decay following completes");
                std::printf("%s\n", error.toUtf8().constData());
                return 1;
            }
            check(true, "transient run with decay following completes");
            const std::vector<double> got = stepIntegrals(r.tallies[0]);
            double sum = 0.0;
            for (double v : got) sum += v;
            std::vector<double> expected(static_cast<std::size_t>(steps), 0.0);
            double expectedSum = 0.0;
            const int sub = 4000;
            for (int k = 0; k < steps; ++k) {
                for (int i = 0; i < sub; ++i) {
                    const double t = (k + (i + 0.5) / sub) * (tEnd / steps);
                    const double a = na0 * std::exp(-la * t);
                    expected[static_cast<std::size_t>(k)] += (a * 0.0103972077 + bateman(t, la, lb, 0.7, na0) * 0.0115524530) * (tEnd / steps) / sub;
                }
                expectedSum += expected[static_cast<std::size_t>(k)];
            }
            const double nHist = 20000.0 * 5.0;
            double worstSigma = 0.0;
            for (int k = 0; k < steps; ++k) {
                const double fg = got[static_cast<std::size_t>(k)] / sum;
                const double fe = expected[static_cast<std::size_t>(k)] / expectedSum;
                const double s = std::sqrt(fe * (1.0 - fe) / nHist);
                worstSigma = std::max(worstSigma, std::abs(fg - fe) / s);
                std::printf("step %d: fraction of emitted photons %.5f, analytic %.5f\n", k, fg, fe);
            }
            std::printf("largest deviation of the time-resolved flux from the Bateman prediction: %.2f sigma\n", worstSigma);
            check(worstSigma < 4.0, "time-resolved transport follows the decay chain (every step within 4 sigma)");
            check(std::abs(r.sourceIntensity - exactTotal) / exactTotal < 2e-3, "reported source strength equals the analytic number of emitted photons");
        }
        {
            SimulationResults r;
            Project p = pulsedCube("Xa", false, 10, 200.0, 20000, 5);
            QString msg;
            const bool ok = run(p, &r, &msg);
            check(ok, "transient run without decay following completes");
            if (ok) {
                const std::vector<double> got = stepIntegrals(r.tallies[0]);
                double sum = 0.0;
                for (double v : got) sum += v;
                double worstSigma = 0.0;
                for (double v : got) {
                    const double s = std::sqrt(0.1 * 0.9 / 100000.0);
                    worstSigma = std::max(worstSigma, std::abs(v / sum - 0.1) / s);
                }
                check(worstSigma < 4.0, "without decay following the emission is uniform in time (every step within 4 sigma)");
            }
        }
        {
            QString msg;
            const QString path = QString::fromUtf8(data) + QStringLiteral("/neutron/Cf252.h5");
            if (QFile::exists(path)) {
                Project p = pulsedCube("Cf252", false, 2, 1.0, 1000, 2);
                p.bodies.back().source.particle = ParticleType::Neutron;
                p.bodies.back().source.intensity = 1.0e9;
                p.tallies[0].particles = {"Neutron"};
                p.bodies[0].material.components = {{"H1", 100.0}};
                QStringList warnings;
                DecayLibrary::instance().load(QStringLiteral(":/data/decay/decay_chain.xml"), &msg);
                auto model = TransportModel::build(p, TransportOptions{}, &msg, &warnings, nullptr);
                check(model != nullptr, "a Cf252 neutron emission source builds from the nuclear data");
                if (model) {
                    auto cf = Nuclide::load(path.toStdString(), "Cf252", 294.0);
                    const double nu = cf->nu(0.0253, EmissionMode::Total);
                    const double expected = 1.0e9 * 0.03092 * nu;
                    std::printf("Cf252: nu(total) %.4f from the nuclear data, spontaneous-fission neutrons per second %.6e (expected %.6e)\n", nu, model->emission[0].total(), expected);
                    check(std::abs(model->emission[0].total() - expected) / expected < 1e-12, "spontaneous-fission neutron rate equals activity times branching ratio times nu");
                    std::uint64_t seed = initSeed(2, 5);
                    double sum = 0.0, sum2 = 0.0;
                    const int n = 200000;
                    for (int i = 0; i < n; ++i) {
                        const double e = model->emission[0].sampleEnergy(0.5, &seed);
                        sum += e;
                        sum2 += e * e;
                    }
                    const double mean = sum / n, sigma = std::sqrt((sum2 / n - mean * mean) / n);
                    std::printf("Cf252 spontaneous-fission neutron mean energy %.4f +- %.4f MeV\n", mean * 1e-6, sigma * 1e-6);
                    check(mean > 2.0e6 && mean < 2.3e6, "mean spontaneous-fission neutron energy is about 2.1 MeV");
                }
            } else {
                std::printf("Cf252 neutron data not found: skipping spontaneous-fission test\n");
            }
        }
    } else {
        std::printf("KEFF_TEST_DATA not set: skipping transport tests\n");
    }

    QString bundled;
    DecayLibrary& full = DecayLibrary::instance();
    const QByteArray chainPath = qgetenv("KEFF_CHAIN_TEST");
    const QString realPath = chainPath.isEmpty() ? QStringLiteral(":/data/decay/decay_chain.xml") : QString::fromUtf8(chainPath);
    Q_INIT_RESOURCE(decay);
    check(full.load(realPath, &bundled), "evaluated decay chain file is read");
    const DecayNuclide* co = full.find("Co60");
    check(co && std::abs(co->halfLife - 166344200.0) < 1.0, "Co60 half-life equals the chain value");
    double y1173 = 0.0, y1332 = 0.0, total = 0.0;
    if (co && co->spectrum("photon")) {
        const EmissionSpectrum* s = co->spectrum("photon");
        for (std::size_t i = 0; i < s->x.size(); ++i) {
            if (std::abs(s->x[i] - 1173228.0) < 1.0) y1173 = s->p[i] / co->lambda();
            if (std::abs(s->x[i] - 1332492.0) < 1.0) y1332 = s->p[i] / co->lambda();
        }
        total = co->yieldPerDecay("photon");
    }
    std::printf("Co60 per decay: 1173.228 keV %.6f, 1332.492 keV %.6f, all photon lines %.6f\n", y1173, y1332, total);
    check(std::abs(y1173 - 0.9985) < 1e-9 && std::abs(y1332 - 0.999826) < 1e-9, "Co60 gamma-line yields per decay equal the independently parsed chain values");
    check(std::abs(total - 1.9985978370967459) < 1e-9, "Co60 total photon yield per decay equals the independently parsed value");

    const DecayChain cs = DecayChain::build(full, "Cs137");
    const DecayNuclide* cs137 = full.find("Cs137");
    const DecayNuclide* ba = full.find("Ba137_m1");
    check(cs137 && ba && cs.indexOf("Ba137_m1") >= 0 && cs.indexOf("Ba137") >= 0, "Cs137 chain reaches Ba137m and Ba137");
    if (cs137 && ba) {
        const double l1 = cs137->lambda(), l2 = ba->lambda();
        double w = 0.0;
        for (const double t : {600.0, 3600.0, 36000.0, 3.15576e7, 9.46728e8, 3.0e9}) {
            std::vector<double> n0(cs.names.size(), 0.0);
            n0[static_cast<std::size_t>(cs.indexOf("Cs137"))] = 1.0;
            const std::vector<double> n = cs.evolve(n0, t);
            const double b = bateman(t, l1, l2, 0.94699451, 1.0);
            const double a = std::exp(-l1 * t);
            w = std::max({w, std::abs(n[static_cast<std::size_t>(cs.indexOf("Ba137_m1"))] - b) / b, std::abs(n[static_cast<std::size_t>(cs.indexOf("Cs137"))] - a) / a});
        }
        std::printf("Cs137 to Ba137m ingrowth against analytic Bateman, largest relative deviation %.3e\n", w);
        check(w < 1e-9, "Cs137 to Ba137m ingrowth matches the analytic Bateman solution with the chain data");
        SourceDef cd;
        cd.particle = ParticleType::Photon;
        cd.emissionNuclide = "Cs137";
        cd.intensity = 3.7e10;
        EmissionTimeline direct, grown;
        QString e1;
        check(EmissionTimeline::build(cd, 0.0, 0.0, 1.0, false, {}, &direct, &e1), "Cs137 emission without daughters is built");
        check(EmissionTimeline::build(cd, 0.0, 0.0, 3600.0, true, {}, &grown, &e1), "Cs137 emission with daughters is built");
        const double secular = grown.rateAt(3600.0) / (3.7e10 * 0.94699451 * ba->yieldPerDecay("photon"));
        std::printf("Ba137m photon rate after 1 h relative to the secular-equilibrium value: %.6f\n", secular);
        check(std::abs(secular - 1.0) < 2e-3, "Ba137m daughter lines reach equilibrium with the parent (661.657 keV line source)");
        check(direct.total() < 1.0e-3 * grown.rateAt(3600.0), "without daughters the Cs137 source emits almost no photons");
    }

    std::printf(failures == 0 ? "TIMEDEP DECAY PASSED\n" : "TIMEDEP DECAY FAILED\n");
    return failures == 0 ? 0 : 1;
}
