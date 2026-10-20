#include <QCoreApplication>
#include <QFile>
#include <QMap>
#include <QStringList>
#include <QTextStream>
#include <cstdio>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

QMap<QString, QString> parseOptions(int argc, char** argv, int first) {
    QMap<QString, QString> options;
    for (int i = first; i < argc; ++i) {
        const QString item = QString::fromUtf8(argv[i]);
        const int eq = item.indexOf('=');
        if (eq > 0) options.insert(item.left(eq), item.mid(eq + 1));
    }
    return options;
}

Material makeMaterial(const QString& composition, double density, const QString& table) {
    Material material;
    material.percentMode = PercentMode::Atom;
    material.densityUnit = DensityUnit::AtomPerBarnCm;
    for (const QString& part : composition.split(',', Qt::SkipEmptyParts)) {
        const QStringList kv = part.split(':');
        material.components.push_back({kv[0], kv[1].toDouble()});
    }
    material.density = density;
    if (!table.isEmpty() && table != QStringLiteral("none")) material.thermal = {{QStringLiteral("H1"), table}};
    return material;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 3) {
        std::printf("usage: variance_case DATA_DIR k|slab key=value ...\n");
        return 2;
    }
    NuclearLibrary& lib = NuclearLibrary::instance();
    if (!lib.load(QString::fromUtf8(argv[1]))) {
        std::printf("library failed to load\n");
        return 1;
    }
    const QString kind = QString::fromUtf8(argv[2]);
    const QMap<QString, QString> o = parseOptions(argc, argv, 3);
    auto num = [&](const QString& key, double fallback) { return o.contains(key) ? o.value(key).toDouble() : fallback; };
    auto text = [&](const QString& key, const QString& fallback) { return o.contains(key) ? o.value(key) : fallback; };

    Project p;
    p.title = "VARIANCE case";
    p.mode = kind == QStringLiteral("k") ? SimMode::Eigenvalue : SimMode::SteadyState;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = static_cast<long long>(num("particles", 10000));
    p.settings.batches = static_cast<int>(num("batches", 100));
    p.settings.inactiveBatches = static_cast<int>(num("inactive", 30));
    p.settings.seed = static_cast<int>(num("seed", 11));
    AdvancedSettings& adv = p.settings.advanced;
    VarianceReductionSettings& vr = adv.variance;
    vr.survivalBiasing = num("survival", 0) != 0.0;
    vr.weightCutoff = num("cutoff", vr.weightCutoff);
    vr.weightSurvive = num("survive", vr.weightSurvive);
    vr.weightWindows = num("ww", 0) != 0.0;
    vr.meshX = static_cast<int>(num("wwnx", 1));
    vr.meshY = static_cast<int>(num("wwny", 1));
    vr.meshZ = static_cast<int>(num("wwnz", 10));
    vr.energyGroups = static_cast<int>(num("wwgroups", 1));
    vr.upperRatio = num("wwupper", vr.upperRatio);
    vr.survivalRatio = num("wwsurvival", vr.survivalRatio);
    vr.maxSplit = static_cast<int>(num("wwsplit", vr.maxSplit));
    vr.updateInterval = static_cast<int>(num("wwinterval", 1));
    vr.maxRealizations = static_cast<int>(num("wwrealizations", vr.maxRealizations));
    vr.errorThreshold = num("wwthreshold", vr.errorThreshold);
    for (const QString& x : text("wwlower", QString()).split(QLatin1Char(','), Qt::SkipEmptyParts)) vr.lowerBounds.append(x.toDouble());
    vr.checkpointSurface = num("wwckptsurf", 0) != 0.0;
    vr.checkpointCollision = num("wwckptcoll", 1) != 0.0;
    vr.sourceBiasing = num("sourcebias", 0) != 0.0;
    vr.biasHalfAngle = num("biasangle", vr.biasHalfAngle);
    vr.biasFraction = num("biasfraction", vr.biasFraction);
    adv.temperatureK = num("temp", adv.temperatureK);
    adv.temperatureMethod = text("tempmethod", "nearest") == QStringLiteral("interpolation") ? TemperatureMethod::Interpolation : TemperatureMethod::Nearest;
    adv.temperatureTolerance = num("temptol", adv.temperatureTolerance);
    adv.dbrc = num("dbrc", 0) != 0.0;
    if (o.contains("dbrcnuclides")) adv.dbrcNuclides = o.value("dbrcnuclides").split(',', Qt::SkipEmptyParts);
    adv.dbrcMinEv = num("dbrcmin", adv.dbrcMinEv);
    adv.dbrcMaxEv = num("dbrcmax", adv.dbrcMaxEv);
    adv.neutronPhotons = num("photons", 0) != 0.0;

    const double density = num("density", 0.1);
    const Material material = makeMaterial(text("composition", "H1:0.0668,O16:0.0334"), density, text("thermal", "none"));
    const double radius = num("radius", 35.0);

    Body body;
    body.id = p.newId();
    body.kind = BodyKind::Primitive;
    body.name = "Body";
    body.material = material;
    if (kind == QStringLiteral("k")) {
        const bool cube = text("shape", "sphere") == QStringLiteral("cube");
        body.primitive = cube ? PrimitiveKind::Cuboid : PrimitiveKind::Sphere;
        if (cube) body.params = {2.0 * radius, 2.0 * radius, 2.0 * radius, 0};
        else body.params = {radius, 0, 0, 0};
        body.transform.position = {0, 0, -radius};
        p.bodies.push_back(body);
    } else {
        const double half = num("half", 30.0);
        const double thick = num("thickness", 40.0);
        body.primitive = PrimitiveKind::Cuboid;
        body.params = {2.0 * half, 2.0 * half, thick, 0};
        body.transform.position = {0, 0, 0};
        p.bodies.push_back(body);
        Body src;
        src.id = p.newId();
        src.kind = BodyKind::PointSource;
        src.name = "Source";
        src.source.enabled = true;
        src.source.particle = ParticleType::Neutron;
        src.source.spectrum = SpectrumType::Monoenergetic;
        src.source.energyMeV = num("energy", 14.0);
        src.source.intensity = 1.0;
        src.source.angle = text("angle", "mono") == QStringLiteral("iso") ? AngleType::Isotropic : AngleType::Monodirectional;
        src.source.direction = {0, 0, 1};
        src.transform.position = {num("sourcex", 3.75), num("sourcey", 3.75), num("sourcez", 0.001)};
        p.bodies.push_back(src);
        TallyDef t;
        t.name = "flux";
        t.score = "flux";
        t.particles = QStringList{QStringLiteral("Neutron")};
        t.resolution = static_cast<int>(num("resolution", 8));
        p.tallies.append(t);
        if (adv.neutronPhotons) {
            TallyDef tp = t;
            tp.name = "photon flux";
            tp.particles = QStringList{QStringLiteral("Photon")};
            p.tallies.append(tp);
            TallyDef th = tp;
            th.name = "photon heating";
            th.score = "heating";
            p.tallies.append(th);
            TallyDef nh = t;
            nh.name = "neutron heating";
            nh.score = "heating";
            p.tallies.append(nh);
        }
    }

    QString error;
    QStringList warnings;
    TransportOptions options;
    options.temperatureK = adv.temperatureK;
    auto model = TransportModel::build(p, options, &error, &warnings, nullptr);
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
    for (const QString& w : res.warnings) std::printf("warning %s\n", w.toUtf8().constData());
    if (kind == QStringLiteral("k")) {
        std::printf("kcombined %.6f %.6f\n", res.kCombined.mean, res.kCombined.stdev);
        std::printf("kcollision %.6f %.6f\n", res.kCollision.mean, res.kCollision.stdev);
        std::printf("kabsorption %.6f %.6f\n", res.kAbsorption.mean, res.kAbsorption.stdev);
        std::printf("ktracklength %.6f %.6f\n", res.kTracklength.mean, res.kTracklength.stdev);
    }
    std::printf("leakage %.8f %.8f\n", res.leakage.mean, res.leakage.stdev);
    std::printf("seconds %.2f lost %lld histories %lld\n", res.seconds, res.lostParticles, res.totalHistories);
    for (const TallyResult& t : res.tallies) {
        const double voxel = (t.hi.x - t.lo.x) / t.nx * (t.hi.y - t.lo.y) / t.ny * (t.hi.z - t.lo.z) / t.nz;
        const int ix = t.nx / 2, iy = t.ny / 2;
        std::printf("tally %s %s nz %d\n", t.def.name.toUtf8().constData(), t.particle.toUtf8().constData(), t.nz);
        std::printf("mesh %d %d %d %.9g %.9g %.9g %.9g %.9g %.9g\n", t.nx, t.ny, t.nz, t.lo.x, t.lo.y, t.lo.z, t.hi.x, t.hi.y, t.hi.z);
        double total = 0.0;
        for (double m : t.mean) total += m * voxel;
        std::printf("tallysum %.8e\n", total);
        for (int iz = 0; iz < t.nz; ++iz) {
            const std::size_t bin = (static_cast<std::size_t>(ix) * t.ny + iy) * t.nz + iz;
            std::printf("axis %d %.8e %.8e\n", iz, t.mean[bin] * voxel, t.stdev[bin] * voxel);
        }
    }
    return 0;
}
