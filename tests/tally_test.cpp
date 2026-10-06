#include <algorithm>
#include <cmath>
#include <cstdio>

#include <QCoreApplication>
#include <QFile>

#include "data/DoseData.h"
#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Field.h"
#include "transport/ResultsIO.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-78s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

Project makeProject(int groups, long long particles, int batches, int seed) {
    Project proj;
    proj.title = "Tally cube";
    proj.mode = SimMode::SteadyState;
    proj.background = Material{};
    proj.background.components = {{"H1", 100.0}};
    proj.background.density = 1e-12;
    proj.settings.particlesPerBatch = particles;
    proj.settings.batches = batches;
    proj.settings.inactiveBatches = 0;
    proj.settings.seed = seed;
    TallyDef t;
    t.name = "Flux";
    t.score = "flux";
    t.particles = QStringList{QStringLiteral("Neutron"), QStringLiteral("Photon")};
    t.resolution = 6;
    t.energyGroups = groups;
    t.energyMinEv = 1e-3;
    t.energyMaxEv = 2e7;
    proj.tallies.append(t);
    Body cube;
    cube.id = proj.newId();
    cube.kind = BodyKind::Primitive;
    cube.primitive = PrimitiveKind::Cuboid;
    cube.params = {20.0, 20.0, 20.0, 0};
    cube.transform.position = {0, 0, -10.0};
    cube.material.components = {{"H1", 66.7}, {"O16", 33.3}};
    cube.material.density = 0.8;
    cube.name = "Cube";
    proj.bodies.push_back(cube);
    for (const ParticleType particle : {ParticleType::Neutron, ParticleType::Photon}) {
        Body src;
        src.id = proj.newId();
        src.kind = BodyKind::PointSource;
        src.name = "Source";
        src.source.enabled = true;
        src.source.particle = particle;
        src.source.spectrum = SpectrumType::Monoenergetic;
        src.source.energyMeV = 1.0;
        src.source.intensity = 1.0;
        proj.bodies.push_back(src);
    }
    return proj;
}

bool run(const Project& proj, SimulationResults* out) {
    QString message;
    QStringList warnings;
    auto model = TransportModel::build(proj, TransportOptions{}, &message, &warnings, nullptr);
    if (!model) {
        std::printf("build failed: %s\n", qPrintable(message));
        return false;
    }
    RunCallbacks cb;
    *out = runSimulation(proj, *model, cb);
    return out->ok && out->lostParticles == 0;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const char* dataEnv = std::getenv("KEFF_TEST_DATA");
    if (!dataEnv) {
        std::printf("KEFF_TEST_DATA not set: skipping tally tests\n");
        return 0;
    }
    check(NuclearLibrary::instance().load(QString::fromUtf8(dataEnv)), "nuclear data library loads");

    SimulationResults res;
    check(run(makeProject(4, 4000, 20, 1), &res), "neutron and photon source run completes");
    check(res.tallies.size() == 2, "one result per particle type");
    check(res.tallies.size() == 2 && res.tallies[0].particle == "Neutron" && res.tallies[1].particle == "Photon", "results are labelled by particle");
    check(res.covariances.size() == 1, "one covariance block links the two particle results");
    if (res.tallies.size() != 2) return 1;

    const TallyResult& n = res.tallies[0];
    check(n.ne == 4 && n.slotCount() == 5 && n.energyEdges.size() == 5, "four energy groups plus an all-energies slot, five edges");
    check(std::abs(n.energyEdges.front() - 1e-3) < 1e-15 && std::abs(n.energyEdges.back() - 2e7) < 1.0, "group edges span the requested range");
    bool logSpaced = true;
    for (std::size_t g = 1; g + 1 < n.energyEdges.size(); ++g)
        logSpaced &= std::abs(std::log(n.energyEdges[g + 1] / n.energyEdges[g]) - std::log(n.energyEdges[g] / n.energyEdges[g - 1])) < 1e-9;
    check(logSpaced, "group edges are equally spaced in log energy");

    const std::size_t voxels = static_cast<std::size_t>(n.nx) * static_cast<std::size_t>(n.ny) * static_cast<std::size_t>(n.nz);
    for (const TallyResult& t : res.tallies) {
        double worst = 0.0, total = 0.0;
        for (std::size_t b = 0; b < voxels; ++b) {
            double sum = 0.0;
            for (int g = 0; g < t.ne; ++g) sum += t.mean[static_cast<std::size_t>(g) * voxels + b];
            const double all = t.mean[static_cast<std::size_t>(t.ne) * voxels + b];
            total += all;
            if (all > 0.0) worst = std::max(worst, std::abs(sum - all) / all);
        }
        const QByteArray label = (t.particle + QStringLiteral(": groups add up to the all-energies slot")).toUtf8();
        check(worst < 1e-9 && total > 0.0, label.constData());
    }

    const std::size_t lastGroupSlot = static_cast<std::size_t>(n.ne - 1) * voxels;
    double hardest = 0.0, hardestPhoton = 0.0;
    const TallyResult& ph = res.tallies[1];
    for (std::size_t b = 0; b < voxels; ++b) {
        hardest += n.mean[lastGroupSlot + b];
        hardestPhoton += ph.mean[lastGroupSlot + b];
    }
    check(hardest > 0.0 && hardestPhoton > 0.0, "the highest group (1 MeV sources lie in the top decades) is populated for both particles");

    FieldRequest request;
    request.name = "Flux";
    request.particles = {"Neutron", "Photon"};
    request.group = -1;
    const Field both = extractField(res, request);
    request.particles = {"Neutron"};
    const Field onlyN = extractField(res, request);
    request.particles = {"Photon"};
    const Field onlyP = extractField(res, request);
    check(both.ok && onlyN.ok && onlyP.ok, "fields are extracted for selected particles");
    double sumError = 0.0;
    for (std::size_t b = 0; b < voxels; ++b) sumError = std::max(sumError, std::abs(both.mean[b] - onlyN.mean[b] - onlyP.mean[b]));
    check(sumError < 1e-15, "the field of two particles is the sum of the single-particle fields");
    request.particles = {"Neutron"};
    request.group = 1;
    const Field groupN = extractField(res, request);
    check(groupN.ok && std::abs(groupN.mean[voxels / 2] - n.mean[voxels + voxels / 2]) < 1e-300, "a single group is read from its own slot");
    request.particles = {"Gamma"};
    check(!extractField(res, request).ok, "a particle without results gives no field");

    {
        SimulationResults synthetic;
        for (const char* particle : {"Neutron", "Photon", "Gamma"}) {
            TallyResult t;
            t.def.name = "S";
            t.particle = QString::fromLatin1(particle);
            t.mean = {1.0};
            t.stdev = {1.0};
            synthetic.tallies.push_back(t);
        }
        synthetic.covariances.push_back({0, 1, {0.5}});
        synthetic.covariances.push_back({0, 2, {-0.25}});
        synthetic.covariances.push_back({1, 2, {0.0}});
        FieldRequest sr;
        sr.name = "S";
        sr.particles = {"Neutron", "Photon"};
        check(std::abs(extractField(synthetic, sr).stdev[0] - std::sqrt(3.0)) < 1e-12, "variance of a sum of two results includes twice the covariance");
        sr.particles = {"Neutron", "Photon", "Gamma"};
        check(std::abs(extractField(synthetic, sr).stdev[0] - std::sqrt(3.0 + 1.0 - 0.5)) < 1e-12, "variance of a sum of three results includes every pair");
        sr.particles = {"Photon", "Gamma"};
        check(std::abs(extractField(synthetic, sr).stdev[0] - std::sqrt(2.0)) < 1e-12, "a subset uses only its own pairs");
    }


    {
        const char* files[] = {":/data/icrp116/photons.txt", ":/data/icrp116/neutrons.txt"};
        const char* names[] = {"Photon", "Neutron"};
        for (int k = 0; k < 2; ++k) {
            QFile f(QString::fromLatin1(files[k]));
            const DoseTable* table = DoseTable::forParticle(QString::fromLatin1(names[k]));
            check(f.open(QIODevice::ReadOnly) && table != nullptr, "the ICRP 116 table is embedded and parsed");
            if (!table) continue;
            std::vector<std::vector<double>> rows;
            for (const QByteArray& raw : f.readAll().split('\n')) {
                const QList<QByteArray> parts = raw.simplified().split(' ');
                bool ok = false;
                if (parts.size() != 7) continue;
                parts[0].toDouble(&ok);
                if (!ok) continue;
                std::vector<double> row;
                for (const QByteArray& part : parts) row.push_back(part.toDouble());
                rows.push_back(row);
            }
            bool exact = rows.size() == table->size();
            for (std::size_t i = 0; i < rows.size() && exact; ++i)
                for (int g = 0; g < 6; ++g) exact &= std::abs(table->coefficient(g, rows[i][0] * 1e6) - rows[i][static_cast<std::size_t>(g + 1)]) <= 1e-12 * rows[i][static_cast<std::size_t>(g + 1)];
            const QByteArray label = (QString::fromLatin1(names[k]) + QStringLiteral(": coefficients equal every tabulated value of the file for all six geometries")).toUtf8();
            check(exact && rows.size() > 20, label.constData());
            const double e0 = rows[5][0], e1 = rows[6][0], v0 = rows[5][6], v1 = rows[6][6];
            const double em = std::sqrt(e0 * e1);
            check(std::abs(table->coefficient(5, em * 1e6) - std::sqrt(v0 * v1)) < 1e-12 * std::sqrt(v0 * v1), "the geometric mean of two energies gives the geometric mean of their coefficients");
            check(table->coefficient(5, table->minEnergyEv() * 0.5) == 0.0 && table->coefficient(5, table->maxEnergyEv() * 2.0) == 0.0, "energies outside the table score no dose");
        }
        check(DoseTable::forParticle(QStringLiteral("Alpha")) == nullptr, "a particle without a table has none");
    }

    for (const ParticleType particle : {ParticleType::Photon, ParticleType::Neutron}) {
        Project proj = makeProject(1, 20000, 5, 3);
        proj.bodies.clear();
        proj.tallies.clear();
        const QString name = particle == ParticleType::Photon ? QStringLiteral("Photon") : QStringLiteral("Neutron");
        for (const char* score : {"flux", "dose", "current"}) {
            TallyDef t;
            t.name = QString::fromLatin1(score);
            t.score = QString::fromLatin1(score);
            t.particles = QStringList{name};
            t.resolution = 6;
            t.doseGeometry = "AP";
            t.component = 0;
            proj.tallies.append(t);
        }
        Body src;
        src.id = proj.newId();
        src.kind = BodyKind::PointSource;
        src.name = "Source";
        src.source.enabled = true;
        src.source.particle = particle;
        src.source.spectrum = SpectrumType::Monoenergetic;
        src.source.energyMeV = 1.0;
        src.source.angle = AngleType::Monodirectional;
        src.source.direction = {1.0, 0.0, 0.0};
        src.source.intensity = 1.0;
        proj.bodies.push_back(src);
        Body filler;
        filler.id = proj.newId();
        filler.kind = BodyKind::Primitive;
        filler.primitive = PrimitiveKind::Cuboid;
        filler.params = {20.0, 20.0, 20.0, 0};
        filler.transform.position = {0, 0, -10.0};
        filler.material.components = {{"H1", 100.0}};
        filler.material.density = 1e-10;
        filler.name = "Vacuum-like cube";
        proj.bodies.push_back(filler);
        SimulationResults vac;
        const bool ran = run(proj, &vac);
        const QByteArray ranLabel = (name + QStringLiteral(" beam in a near-vacuum cube runs with flux, dose and current")).toUtf8();
        check(ran && vac.tallies.size() == 3, ranLabel.constData());
        if (!ran || vac.tallies.size() != 3) continue;
        auto integral = [](const TallyResult& t) {
            const double voxel = (t.hi.x - t.lo.x) / t.nx * (t.hi.y - t.lo.y) / t.ny * (t.hi.z - t.lo.z) / t.nz;
            double sum = 0.0;
            for (double m : t.mean) sum += m * voxel;
            return sum;
        };
        const DoseTable* table = DoseTable::forParticle(name);
        const double expected = table->coefficient(0, 1.0e6);
        const double flux = integral(vac.tallies[0]);
        const double dose = integral(vac.tallies[1]);
        const double current = integral(vac.tallies[2]);
        std::printf("%s: flux integral %.6g, dose integral %.6g, dose per flux %.6g, table %.6g, current integral %.6g\n", qPrintable(name), flux, dose, dose / flux, expected, current);
        const QByteArray doseLabel = (name + QStringLiteral(": dose per unit track length equals the tabulated coefficient at the source energy")).toUtf8();
        check(flux > 0.0 && std::abs(dose / flux - expected) < 1e-6 * expected, doseLabel.constData());
        const QByteArray curLabel = (name + QStringLiteral(": the x current of a beam along +x equals the flux")).toUtf8();
        check(std::abs(current - flux) < 1e-6 * flux, curLabel.constData());
    }

    {
        Project proj = makeProject(1, 4000, 10, 5);
        proj.tallies.clear();
        const char* mtNames[] = {"capture", "reaction", "reaction", "reaction"};
        const int mts[] = {0, 102, 2, 777};
        for (int i = 0; i < 4; ++i) {
            TallyDef t;
            t.name = QStringLiteral("r%1").arg(i);
            t.score = QString::fromLatin1(mtNames[i]);
            t.reactionMt = mts[i] ? mts[i] : 102;
            t.particles = QStringList{QStringLiteral("Neutron")};
            t.resolution = 6;
            proj.tallies.append(t);
        }
        SimulationResults rr;
        check(run(proj, &rr), "reaction tallies run");
        auto integral = [](const TallyResult& t) {
            const double voxel = (t.hi.x - t.lo.x) / t.nx * (t.hi.y - t.lo.y) / t.ny * (t.hi.z - t.lo.z) / t.nz;
            double sum = 0.0;
            for (double m : t.mean) sum += m * voxel;
            return sum;
        };
        check(rr.tallies.size() == 3, "an MT number that no nuclide has is skipped, the others are kept");
        bool warned = false;
        for (const QString& w : rr.warnings) warned |= w.contains("MT 777");
        check(warned, "the skipped MT number is reported in the run warnings");
        if (rr.tallies.size() == 3) {
            check(std::abs(integral(rr.tallies[0]) - integral(rr.tallies[1])) <= 1e-12 * std::abs(integral(rr.tallies[1])) && integral(rr.tallies[1]) > 0.0, "reaction MT 102 gives the same result as the capture score");
            check(integral(rr.tallies[2]) > integral(rr.tallies[1]), "elastic scattering (MT 2) exceeds capture (MT 102) in hydrogenous material");
        }
    }

    QString error;
    SimulationResults loaded;
    check(resultsFromJson(resultsToJson(res), &loaded, &error), "results with particles, groups and covariances round-trip");
    bool same = loaded.tallies.size() == res.tallies.size() && loaded.covariances.size() == res.covariances.size();
    if (same) {
        same &= loaded.tallies[1].particle == "Photon" && loaded.tallies[0].ne == 4 && loaded.tallies[0].energyEdges == res.tallies[0].energyEdges;
        same &= loaded.tallies[0].mean == res.tallies[0].mean && loaded.covariances[0].value == res.covariances[0].value;
    }
    check(same, "round-trip keeps particle, edges, means and covariances");

    {
        const int runs = 40;
        const long long particles = 3000;
        std::size_t probe = 0;
        double bestBalance = -1.0;
        for (std::size_t b = 0; b < voxels; ++b) {
            const double balance = std::min(onlyN.mean[b], onlyP.mean[b]);
            if (balance > bestBalance && std::max(onlyN.mean[b], onlyP.mean[b]) < 2.0 * balance) {
                bestBalance = balance;
                probe = b;
            }
        }
        check(bestBalance > 0.0, "a voxel where both particle types contribute comparably exists");
        request.particles = {"Neutron", "Photon"};
        request.group = -1;
        SimulationResults reference;
        check(run(makeProject(1, particles, runs, 7), &reference), "reference run for the uncertainty of a particle sum completes");
        const Field refField = extractField(reference, request);
        double independent = 0.0;
        {
            std::vector<double> samples;
            for (int s = 0; s < runs; ++s) {
                SimulationResults one;
                if (!run(makeProject(1, particles, 1, 100 + s), &one)) {
                    samples.clear();
                    break;
                }
                request.particles = {"Neutron", "Photon"};
                const Field f = extractField(one, request);
                samples.push_back(f.mean[probe]);
            }
            double m = 0.0;
            for (double v : samples) m += v;
            m /= static_cast<double>(samples.size());
            double var = 0.0;
            for (double v : samples) var += (v - m) * (v - m);
            var /= static_cast<double>(samples.size() - 1);
            independent = std::sqrt(var / static_cast<double>(runs));
        }
        request.particles = {"Neutron"};
        const Field rn = extractField(reference, request);
        request.particles = {"Photon"};
        const Field rp = extractField(reference, request);
        const double withCov = refField.stdev[probe];
        const double withoutCov = std::sqrt(rn.stdev[probe] * rn.stdev[probe] + rp.stdev[probe] * rp.stdev[probe]);
        std::printf("voxel uncertainty of the particle sum: with covariance %.4g, independent quadrature %.4g, from %d repeated runs %.4g\n", withCov, withoutCov, runs, independent);
        check(independent > 0.0 && std::abs(withCov - independent) < 0.35 * independent, "uncertainty of a particle sum with covariance matches repeated independent runs within 35 percent");
    }

    std::printf(failures == 0 ? "TALLY PASSED (0 failures)\n" : "TALLY FAILED (%d failures)\n", failures);
    return failures == 0 ? 0 : 1;
}
