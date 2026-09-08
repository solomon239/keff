#include <QCoreApplication>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Rng.h"
#include "transport/Simulation.h"
#include "transport/ThermalData.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-78s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

bool near(double a, double b, double rel) { return std::abs(a - b) <= rel * std::max(std::abs(a), std::abs(b)); }

struct Moments {
    double mean = 0.0;
    double error = 0.0;
};

template <typename F>
Moments sampleMean(int n, F&& draw) {
    double s = 0.0, s2 = 0.0;
    for (int i = 0; i < n; ++i) {
        const double x = draw();
        s += x;
        s2 += x * x;
    }
    const double m = s / n;
    return {m, std::sqrt(std::max(s2 / n - m * m, 0.0) / n)};
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QByteArray endf = qgetenv("KEFF_TEST_THERMAL");
    const QByteArray jeff = qgetenv("KEFF_TEST_THERMAL_JEFF");
    if (endf.isEmpty()) {
        std::printf("KEFF_TEST_THERMAL not set: skipping thermal scattering tests\n");
        return 0;
    }
    const std::string dir = endf.toStdString();

    auto water = ThermalScattering::load(dir + "/c_H_in_H2O.h5", "c_H_in_H2O", 293.6);
    check(water->nuclides.size() == 1 && water->nuclides[0] == "H1", "c_H_in_H2O lists H1 as its nuclide");
    check(water->hasNuclide("H1") && !water->hasNuclide("O16"), "nuclide membership test");
    check(near(water->energyMax, 4.46, 1e-12), "c_H_in_H2O energy_max is read (4.46 eV)");
    check(std::abs(water->temperatureK - 293.6) < 0.1, "c_H_in_H2O temperature selected from kTs");

    double el = -1.0, inel = -1.0;
    water->calculateXs(0.0253, el, inel);
    check(el == 0.0, "c_H_in_H2O has no elastic part");
    check(near(inel, 52.148300, 1e-6), "inelastic cross section at 0.0253 eV equals independent h5py interpolation");
    water->calculateXs(1.0, el, inel);
    check(near(inel, 21.577194, 1e-6), "inelastic cross section at 1 eV equals independent h5py interpolation");

    auto graphite = ThermalScattering::load(dir + "/c_Graphite.h5", "c_Graphite", 293.6);
    check(graphite->hasNuclide("C12") && graphite->hasNuclide("C0"), "c_Graphite lists C0, C12 and C13");
    check(std::abs(graphite->temperatureK - 296.0) < 0.5, "c_Graphite is tabulated at 296 K");
    graphite->calculateXs(0.001, el, inel);
    check(el == 0.0, "coherent elastic is zero below the first Bragg edge");
    graphite->calculateXs(0.0253, el, inel);
    check(near(el, 4.710462146561265, 1e-9), "coherent elastic at 0.0253 eV equals independent evaluation");
    graphite->calculateXs(0.5, el, inel);
    check(near(el, 1.237774605774, 1e-9), "coherent elastic at 0.5 eV equals independent evaluation");
    graphite->calculateXs(2.0, el, inel);
    check(near(el, 0.3129786366795, 1e-9), "coherent elastic at 2 eV equals independent evaluation");

    {
        h5::Handle file = h5::openFile(dir + "/c_H_in_H2O.h5");
        h5::Handle group = h5::openGroup(file, "c_H_in_H2O");
        h5::Handle t = h5::openGroup(group, "294K");
        h5::Handle in = h5::openGroup(t, "inelastic");
        h5::Handle dist = h5::openGroup(in, "distribution");
        const h5::Array eo = h5::readDataset(dist, "energy_out");
        const h5::Array mo = h5::readDataset(dist, "mu_out");
        const bool skewed = h5::readBool(dist, "skewed");
        h5::Handle xsd = h5::openDataset(in, "xs");
        const h5::Array xs = h5::readDataset(xsd);
        const std::vector<double> grid(xs.data.begin(), xs.data.begin() + static_cast<std::ptrdiff_t>(xs.cols()));
        const double ein = 0.0253;
        int i;
        double f;
        energyIndex(grid, ein, i, f);
        const std::size_t n = eo.cols(), m = static_cast<std::size_t>(mo.dims[2]);
        std::vector<double> w(n, 1.0);
        if (skewed) {
            w[0] = w[n - 1] = 0.1;
            w[1] = w[n - 2] = 0.4;
        }
        double wsum = 0.0, expectE = 0.0, expectMu = 0.0;
        for (std::size_t j = 0; j < n; ++j) {
            wsum += w[j];
            expectE += w[j] * ((1 - f) * eo.at(static_cast<std::size_t>(i), j) + f * eo.at(static_cast<std::size_t>(i) + 1, j));
            double mu = 0.0;
            for (std::size_t k = 0; k < m; ++k)
                mu += (1 - f) * mo.data[(static_cast<std::size_t>(i) * n + j) * m + k] + f * mo.data[(static_cast<std::size_t>(i + 1) * n + j) * m + k];
            expectMu += w[j] * mu / static_cast<double>(m);
        }
        expectE /= wsum;
        expectMu /= wsum;
        std::uint64_t seed = initSeed(1, 7);
        double eOut, mu;
        const int N = 600000;
        const Moments me = sampleMean(N, [&] {
            water->sample(0.0, 1.0, ein, eOut, mu, &seed);
            return eOut;
        });
        std::uint64_t seed2 = initSeed(2, 7);
        const Moments mm = sampleMean(N, [&] {
            water->sample(0.0, 1.0, ein, eOut, mu, &seed2);
            return mu;
        });
        std::printf("   outgoing energy mean: sampled %.6f +- %.6f, table %.6f\n", me.mean, me.error, expectE);
        std::printf("   cosine mean: sampled %.5f +- %.5f, table %.5f\n", mm.mean, mm.error, expectMu);
        check(skewed, "c_H_in_H2O uses the skewed outgoing energy distribution");
        check(std::abs(me.mean - expectE) < 4.0 * me.error, "mean outgoing energy matches the tabulated equiprobable bins");
        check(std::abs(mm.mean - expectMu) < 4.0 * mm.error + 2e-3, "mean outgoing cosine matches the tabulated cosines");
    }

    {
        h5::Handle file = h5::openFile(dir + "/c_Graphite.h5");
        h5::Handle group = h5::openGroup(file, "c_Graphite");
        h5::Handle t = h5::openGroup(group, "296K");
        h5::Handle el = h5::openGroup(t, "elastic");
        h5::Handle d = h5::openGroup(el, "distribution");
        const h5::Array c = h5::readDataset(d, "coherent_xs");
        const std::size_t n = c.cols();
        const double ein = 0.1;
        std::size_t last = 0;
        while (last + 1 < n && c.at(0, last + 1) < ein) ++last;
        double expect = 0.0;
        for (std::size_t k = 0; k <= last; ++k) expect += c.at(0, k) * (c.at(1, k) - (k ? c.at(1, k - 1) : 0.0));
        expect /= c.at(1, last);
        std::uint64_t seed = initSeed(3, 7);
        bool energyKept = true, inRange = true;
        double eOut, mu;
        const Moments mEdge = sampleMean(500000, [&] {
            graphite->sample(1.0, 1.0, ein, eOut, mu, &seed);
            energyKept &= eOut == ein;
            inRange &= std::abs(mu) <= 1.0;
            return 0.5 * (1.0 - mu) * ein;
        });
        std::printf("   Bragg edge mean: sampled %.6f +- %.6f, structure factors %.6f\n", mEdge.mean, mEdge.error, expect);
        check(energyKept, "coherent elastic scattering leaves the energy unchanged");
        check(inRange, "coherent elastic cosines lie in [-1, 1]");
        check(std::abs(mEdge.mean - expect) < 4.0 * mEdge.error, "Bragg edge selection follows the cumulative structure factors");
    }

    {
        const double kT = water->kT;
        const int bins = 4000;
        const double emax = 1.0;
        std::vector<double> expectedDensity(bins, 0.0);
        double norm = 0.0, expectedMean = 0.0;
        for (int b = 0; b < bins; ++b) {
            const double e = (b + 0.5) * emax / bins;
            double a, s;
            water->calculateXs(e, a, s);
            expectedDensity[static_cast<std::size_t>(b)] = (a + s) * e * std::exp(-e / kT);
            norm += expectedDensity[static_cast<std::size_t>(b)];
            expectedMean += expectedDensity[static_cast<std::size_t>(b)] * e;
        }
        expectedMean /= norm;
        std::uint64_t seed = initSeed(9, 11);
        double e = 0.0253, mu;
        for (int i = 0; i < 2000; ++i) {
            water->sample(0.0, 1.0, e, e, mu, &seed);
        }
        double sum = 0.0, sum2 = 0.0;
        const int N = 3000000;
        for (int i = 0; i < N; ++i) {
            double enext;
            water->sample(0.0, 1.0, e, enext, mu, &seed);
            e = std::min(enext, 4.0);
            sum += e;
            sum2 += e * e;
        }
        const double mean = sum / N;
        std::printf("   equilibrium emission energy: chain mean %.5f eV, detailed-balance expectation %.5f eV (kT = %.5f eV)\n", mean, expectedMean, kT);
        check(std::abs(mean - expectedMean) / expectedMean < 0.03, "repeated scattering relaxes to the detailed-balance spectrum within 3 percent");
    }

    if (!jeff.isEmpty()) {
        const std::string jdir = jeff.toStdString();
        auto cold = ThermalScattering::load(jdir + "/c_Graphite.h5", "c_Graphite", 300.0);
        auto warm = ThermalScattering::load(jdir + "/c_Graphite.h5", "c_Graphite", 420.0);
        auto hot = ThermalScattering::load(jdir + "/c_Graphite.h5", "c_Graphite", 2500.0);
        check(std::abs(cold->temperatureK - 294.0) < 1.0, "JEFF graphite: 300 K request selects the 294 K table");
        check(std::abs(warm->temperatureK - 400.0) < 1.0, "JEFF graphite: 420 K request selects the 400 K table");
        check(std::abs(hot->temperatureK - 2000.0) < 5.0 || std::abs(hot->temperatureK - 3000.0) < 5.0, "JEFF graphite: 2500 K request selects a neighbouring table");
        auto ch2 = ThermalScattering::load(jdir + "/c_H_in_CH2.h5", "c_H_in_CH2", 293.6);
        double e, i;
        ch2->calculateXs(0.0253, e, i);
        check(e > 0.0 && i > 0.0, "JEFF polyethylene has discrete incoherent elastic and inelastic parts");
        std::uint64_t seed = initSeed(4, 5);
        bool kept = true, range = true;
        int elasticDraws = 0;
        for (int n = 0; n < 200000; ++n) {
            double eo, mu;
            ch2->sample(e, e + i, 0.0253, eo, mu, &seed);
            range &= std::abs(mu) <= 1.0;
            if (eo == 0.0253) {
                ++elasticDraws;
            }
        }
        const double frac = static_cast<double>(elasticDraws) / 200000.0;
        kept = std::abs(frac - e / (e + i)) < 0.005;
        check(range, "polyethylene sampled cosines lie in [-1, 1]");
        check(kept, "elastic and inelastic channels are chosen with the ratio of their cross sections");
    }

    const QByteArray synth = qgetenv("KEFF_TEST_THERMAL_SYNTH");
    if (!synth.isEmpty()) {
        auto table = ThermalScattering::load(synth.toStdString(), "c_Synthetic", 300.0);
        double e, i;
        table->calculateXs(0.1, e, i);
        const double expectIncoherent = 20.0 / 2.0 * ((1.0 - std::exp(-2.0)) / 1.0);
        check(near(e, 30.0 + expectIncoherent, 1e-12), "mixed elastic cross section is the sum of coherent and Debye-Waller parts");
        check(near(i, 10.0, 1e-12), "synthetic inelastic cross section is read");

        std::uint64_t seed = initSeed(21, 3);
        const int N = 400000;
        int coherentDraws = 0, edgeZero = 0;
        bool kept = true, range = true;
        double sum = 0.0, sum2 = 0.0;
        int incoherentDraws = 0;
        for (int n = 0; n < N; ++n) {
            double eo, mu;
            table->sample(1.0, 1.0, 0.1, eo, mu, &seed);
            kept &= eo == 0.1;
            range &= std::abs(mu) <= 1.0;
            if (mu == 0.8 || mu == 0.0) {
                ++coherentDraws;
                if (mu == 0.8) ++edgeZero;
            } else {
                ++incoherentDraws;
                sum += mu;
                sum2 += mu * mu;
            }
        }
        const double pc = 30.0 / (30.0 + expectIncoherent);
        const double sigmaP = std::sqrt(pc * (1.0 - pc) / N);
        check(kept && range, "mixed elastic scattering keeps the energy and returns cosines in [-1, 1]");
        check(std::abs(static_cast<double>(coherentDraws) / N - pc) < 4.0 * sigmaP, "mixed elastic picks the coherent part with the ratio of the cross sections");
        const double pe = static_cast<double>(edgeZero) / std::max(coherentDraws, 1);
        check(std::abs(pe - 1.0 / 3.0) < 4.0 * std::sqrt(2.0 / 9.0 / std::max(coherentDraws, 1)), "coherent part selects the first Bragg edge with its structure factor share");
        const double mean = sum / incoherentDraws;
        const double err = std::sqrt(std::max(sum2 / incoherentDraws - mean * mean, 0.0) / incoherentDraws);
        const double expectMean = 1.0 / std::tanh(1.0) - 1.0;
        std::printf("   Debye-Waller mean cosine: sampled %.5f +- %.5f, analytic %.5f\n", mean, err, expectMean);
        check(std::abs(mean - expectMean) < 4.0 * err, "Debye-Waller incoherent elastic cosine follows the analytic mean");

        auto drawEnergy = [&](double ein, double* meanCos, bool* ok) {
            std::uint64_t sd = initSeed(22, 3);
            double s = 0.0, s2 = 0.0, sc = 0.0;
            *ok = true;
            for (int n = 0; n < N; ++n) {
                double eo, mu;
                table->sample(0.0, 1.0, ein, eo, mu, &sd);
                *ok &= std::abs(mu) <= 1.0 && eo >= 0.0 && std::isfinite(eo);
                s += eo;
                s2 += eo * eo;
                sc += mu;
            }
            *meanCos = sc / N;
            const double m = s / N;
            return Moments{m, std::sqrt(std::max(s2 / N - m * m, 0.0) / N)};
        };
        bool ok = true;
        double cosMean = 0.0;
        Moments onGrid = drawEnergy(1.0, &cosMean, &ok);
        std::printf("   continuous inelastic at a grid energy: mean %.5f +- %.5f, analytic 0.5\n", onGrid.mean, onGrid.error);
        check(ok && std::abs(onGrid.mean - 0.5) < 4.0 * onGrid.error, "continuous inelastic outgoing energy matches the tabulated uniform distribution");
        Moments offGrid = drawEnergy(0.2, &cosMean, &ok);
        std::printf("   continuous inelastic off grid: mean %.5f +- %.5f, analytic 0.1475\n", offGrid.mean, offGrid.error);
        check(ok && std::abs(offGrid.mean - 0.1475) < 4.0 * offGrid.error, "continuous inelastic energy rescaling follows the OpenMC adjustment");
    }

    NuclearLibrary& lib = NuclearLibrary::instance();
    const QByteArray libPath = qgetenv("KEFF_TEST_DATA");
    if (libPath.isEmpty()) {
        std::printf("KEFF_TEST_DATA not set: skipping nuclide and transport checks\n");
        std::printf("THERMAL %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
        return failures;
    }
    check(lib.load(QString::fromUtf8(libPath)), "nuclear data library with thermal entries loads");
    check(lib.thermalTables().contains(QStringLiteral("c_H_in_H2O")), "library index lists c_H_in_H2O");

    {
        auto h1 = Nuclide::load(lib.neutronPath(QStringLiteral("H1")).toStdString(), "H1", 293.6);
        MicroXs freeXs, boundXs;
        h1->calculateXs(0.0253, 1, 0, freeXs);
        h1->calculateXs(0.0253, 1, 0, water.get(), 1.0, boundXs);
        double a, b;
        water->calculateXs(0.0253, a, b);
        const double freeElastic = h1->elasticXs(freeXs);
        check(near(boundXs.total, freeXs.total + (a + b) - freeElastic, 1e-12), "total cross section is corrected by the S(a,b) elastic replacement");
        check(near(boundXs.elastic, a + b, 1e-12), "elastic cross section becomes the thermal cross section when the fraction is 1");
        check(boundXs.useSab && !freeXs.useSab, "the S(a,b) flag is set only for the bound evaluation");
        MicroXs partial;
        h1->calculateXs(0.0253, 1, 0, water.get(), 0.5, partial);
        check(near(partial.elastic, 0.5 * (a + b) + 0.5 * freeElastic, 1e-12), "a fraction of 0.5 mixes bound and free elastic cross sections");
    }

    auto runCube = [&](bool bound, double* thermalFlux, double* totalFlux, QStringList* warnings) {
        Project p;
        p.title = "Water cube";
        p.mode = SimMode::SteadyState;
        p.background = Material{};
        p.background.components = {{"H1", 100.0}};
        p.background.density = 1e-12;
        p.settings.particlesPerBatch = 20000;
        p.settings.batches = 10;
        p.settings.inactiveBatches = 0;
        TallyDef thermal;
        thermal.name = "Thermal flux";
        thermal.score = "flux";
        thermal.energyMinEv = 0.0;
        thermal.energyMaxEv = 0.4;
        thermal.resolution = 6;
        p.tallies.append(thermal);
        TallyDef all;
        all.name = "Total flux";
        all.score = "flux";
        all.resolution = 6;
        p.tallies.append(all);
        Body cube;
        cube.id = p.newId();
        cube.kind = BodyKind::Primitive;
        cube.primitive = PrimitiveKind::Cuboid;
        cube.params = {30.0, 30.0, 30.0, 0};
        cube.transform.position = {0, 0, -15.0};
        cube.material.components = {{"H1", 200.0 / 3.0}, {"O16", 100.0 / 3.0}};
        cube.material.density = 1.0;
        if (bound) cube.material.thermal = {{QStringLiteral("H1"), QStringLiteral("c_H_in_H2O")}};
        cube.name = "Water";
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
        auto model = TransportModel::build(p, TransportOptions{}, &error, warnings, nullptr);
        if (!model) {
            std::printf("   model error: %s\n", error.toUtf8().constData());
            return false;
        }
        if (bound) check(!model->thermalTables.empty() && model->materials.size() > 1 && model->materials[1].thermalTable[0] >= 0 && model->materials[1].thermalTable[1] < 0,
                         "H1 is bound to c_H_in_H2O and O16 is left free");
        RunCallbacks cb;
        const SimulationResults res = runSimulation(p, *model, cb);
        if (!res.ok || res.lostParticles != 0) return false;
        auto integral = [&](const TallyResult& r) {
            double sum = 0.0;
            const double voxel = (r.hi.x - r.lo.x) / r.nx * (r.hi.y - r.lo.y) / r.ny * (r.hi.z - r.lo.z) / r.nz;
            for (double m : r.mean) sum += m * voxel;
            return sum;
        };
        *thermalFlux = integral(res.tallies[0]);
        *totalFlux = integral(res.tallies[1]);
        return true;
    };

    double thFree = 0, totFree = 0, thBound = 0, totBound = 0;
    QStringList warnFree, warnBound;
    const bool okFree = runCube(false, &thFree, &totFree, &warnFree);
    const bool okBound = runCube(true, &thBound, &totBound, &warnBound);
    check(okFree && okBound, "water cube runs complete with and without S(a,b) and lose no particles");
    check(warnBound.isEmpty(), "no warning is raised for a bound-hydrogen model");
    std::printf("   thermal (<0.4 eV) track length per source neutron: free gas %.4f, S(a,b) %.4f\n", thFree, thBound);
    std::printf("   total track length per source neutron: free gas %.4f, S(a,b) %.4f\n", totFree, totBound);
    check(thFree > 0.0 && thBound > 0.0 && std::abs(thBound - thFree) / thFree > 0.02, "the S(a,b) treatment changes the thermal flux measurably (more than 2 percent)");

    std::printf("THERMAL %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures;
}
