#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "model/Project.h"
#include "model/Scene.h"
#include "model/Validator.h"
#include "model/Material.h"

using namespace keff;

namespace {

double env(const char* name, double fallback) {
    const char* v = std::getenv(name);
    return v ? std::atof(v) : fallback;
}

Material vacuum() {
    Material m;
    m.components = {{"H1", 100.0}};
    m.density = 1.0e-12;
    return m;
}

Material water() {
    Material m;
    m.presetName = QStringLiteral("Water, Liquid");
    m.components = {{"H1", 66.6667}, {"O16", 33.3333}};
    m.density = 0.998;
    m.thermal = {{QStringLiteral("H1"), QStringLiteral("c_H_in_H2O")}};
    return m;
}

Material uo2(double enrichmentWeightPercent) {
    const double a5 = 235.0439299;
    const double a8 = 238.0507882;
    const double n5 = enrichmentWeightPercent / a5;
    const double n8 = (100.0 - enrichmentWeightPercent) / a8;
    const double f5 = n5 / (n5 + n8);
    Material m;
    m.components = {{"U235", 100.0 / 3.0 * f5}, {"U238", 100.0 / 3.0 * (1.0 - f5)}, {"O16", 200.0 / 3.0}};
    m.density = 10.4;
    return m;
}

Material zirconium() {
    Material m;
    m.components = {{"Zr", 100.0}};
    m.density = 6.55;
    return m;
}

Material boronCarbide() {
    Material m;
    m.components = {{"B10", 15.9}, {"B11", 64.1}, {"C", 20.0}};
    m.density = 2.52;
    return m;
}

Body primitive(Project& p, PrimitiveKind kind, ParamArray params, Vec3 position, const Material& material, const QString& name) {
    Body b;
    b.id = p.newId();
    b.kind = BodyKind::Primitive;
    b.primitive = kind;
    b.params = params;
    b.transform.position = position;
    b.material = material;
    b.name = name;
    b.autoName = false;
    return b;
}

TallyDef tally(const QString& name, const QString& score, const QStringList& particles, int resolution, double eMin = 0.0, double eMax = 2.0e7) {
    TallyDef t;
    t.name = name;
    t.score = score;
    t.particles = particles;
    t.resolution = resolution;
    t.energyMinEv = eMin;
    t.energyMaxEv = eMax;
    return t;
}


Body windowCut(Project& p, double reach, double zBase, double height, double ySign) {
    Material none;
    none.hole = true;
    return primitive(p, PrimitiveKind::Cuboid, {2.0 * reach, 2.0 * reach, height, 0}, {reach, ySign * reach, zBase}, none, QStringLiteral("Cutaway window"));
}

Body windowedTube(Project& p, ParamArray params, double zBase, double reach, const QString& name) {
    Body g;
    g.id = p.newId();
    g.kind = BodyKind::Group;
    g.name = name;
    g.autoName = false;
    g.material = zirconium();
    g.children = {primitive(p, PrimitiveKind::Tube, params, {0, 0, zBase}, zirconium(), name + QStringLiteral(" shell")), windowCut(p, reach, zBase, params[2], -1.0)};
    g.pivot = {0, 0, 0};
    return g;
}

Body domeShell(Project& p, double radius, double wall, Vec3 position, bool down, const QString& name) {
    Body shell;
    shell.id = p.newId();
    shell.kind = BodyKind::Group;
    shell.name = name;
    shell.autoName = false;
    shell.material = zirconium();
    Body outer = primitive(p, PrimitiveKind::Hemisphere, {radius, 0, 0, 0}, {0, 0, 0}, zirconium(), name + QStringLiteral(" outer"));
    Body hole = primitive(p, PrimitiveKind::Hemisphere, {radius - wall, 0, 0, 0}, {0, 0, 0}, Material{}, name + QStringLiteral(" inner"));
    hole.material.hole = true;
    shell.children = {outer, hole, windowCut(p, radius + 1.0, 0.0, radius + 1.0, 1.0)};
    shell.transform.position = position;
    if (down) shell.transform.euler = {180.0, 0.0, 0.0};
    shell.pivot = {0, 0, 0};
    return shell;
}

void addStructure(Project& p, double coreRadius, double height) {
    const double rodTop = 2.0 * height;
    const double barrelR = coreRadius + 1.75;
    const double vesselR = barrelR + 3.0;
    const double bottom = -20.0;
    const double top = rodTop + 10.0;
    p.bodies.push_back(windowedTube(p, {vesselR, vesselR - 1.0, top - bottom, 0}, bottom, vesselR + 1.0, QStringLiteral("Reactor vessel wall")));
    p.bodies.push_back(domeShell(p, vesselR, 1.0, {0, 0, bottom}, true, QStringLiteral("Reactor vessel lower head")));
    p.bodies.push_back(primitive(p, PrimitiveKind::Cylinder, {vesselR, 3.0, 0, 0}, {0, 0, top}, zirconium(), QStringLiteral("Reactor vessel closure plate")));
    p.bodies.push_back(windowedTube(p, {barrelR, barrelR - 0.5, rodTop + 10.0, 0}, -10.0, barrelR + 1.0, QStringLiteral("Core barrel and riser")));
    p.bodies.push_back(primitive(p, PrimitiveKind::Cylinder, {barrelR - 0.6, 3.0, 0, 0}, {0, 0, -3.0}, zirconium(), QStringLiteral("Core support plate")));
    const int coils = 24;
    const double coilR = (barrelR + vesselR - 1.0) / 2.0;
    for (int i = 0; i < coils; ++i) {
        const double a = 2.0 * 3.14159265358979323846 * i / coils;
        if (std::cos(a) > -0.05 && std::sin(a) < 0.05) continue;
        p.bodies.push_back(primitive(p, PrimitiveKind::Tube, {0.8, 0.6, rodTop - 15.0}, {coilR * std::cos(a), coilR * std::sin(a), 10.0}, zirconium(), QStringLiteral("Steam generator tube")));
    }
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j) {
            p.bodies.push_back(primitive(p, PrimitiveKind::Cylinder, {2.4, 30.0, 0, 0}, {i * 8.0, j * 8.0, top + 3.0}, zirconium(), QStringLiteral("Control rod drive mechanism")));
            p.bodies.push_back(primitive(p, PrimitiveKind::Cylinder, {3.2, 3.0, 0, 0}, {i * 8.0, j * 8.0, top + 33.0}, zirconium(), QStringLiteral("Drive mechanism cap")));
        }
    const double contR = vesselR + 12.0;
    const double contBottom = bottom - 20.0;
    const double contTop = top + 45.0;
    p.bodies.push_back(windowedTube(p, {contR, contR - 0.8, contTop - contBottom, 0}, contBottom, contR + 1.0, QStringLiteral("Containment vessel wall")));
    p.bodies.push_back(domeShell(p, contR, 0.8, {0, 0, contTop}, false, QStringLiteral("Containment vessel top head")));
    p.bodies.push_back(domeShell(p, contR, 0.8, {0, 0, contBottom}, true, QStringLiteral("Containment vessel bottom head")));
}

Project smr() {
    const int n = static_cast<int>(env("SMR_N", 25));
    const double pitch = env("SMR_PITCH", 1.26);
    const double height = env("SMR_H", 150.0);
    const double enrichment = env("SMR_E", 4.95);
    const double fuelR = 0.41;
    const double cladR = 0.475;
    const double rodR = 0.40;
    const int rodStride = static_cast<int>(env("SMR_STRIDE", 4));
    Project p;
    p.title = QStringLiteral("Small modular reactor (illustrative)");
    p.mode = SimMode::Eigenvalue;
    p.background = water();
    p.settings.particlesPerBatch = 1000;
    p.settings.batches = 10;
    p.settings.inactiveBatches = 3;
    p.settings.startTime = 0.0;
    p.settings.endTime = 80.0;
    p.settings.timeSteps = 8;
    const double c = (n - 1) / 2.0;
    const double rmax = n / 2.0 * pitch;
    std::vector<Body> rods;
    int pins = 0;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            const double x = (i - c) * pitch;
            const double y = (j - c) * pitch;
            if (std::hypot(x, y) > rmax) continue;
            const bool rod = (i - static_cast<int>(c)) % rodStride == 0 && (j - static_cast<int>(c)) % rodStride == 0;
            if (rod) {
                rods.push_back(primitive(p, PrimitiveKind::Cylinder, {rodR, height, 0, 0}, {x, y, 0.0}, boronCarbide(), QStringLiteral("Rod")));
                continue;
            }
            p.bodies.push_back(primitive(p, PrimitiveKind::Cylinder, {fuelR, height, 0, 0}, {x, y, 0.0}, uo2(enrichment), QStringLiteral("Fuel pin")));
            p.bodies.push_back(primitive(p, PrimitiveKind::Tube, {cladR, fuelR, height, 0}, {x, y, 0.0}, zirconium(), QStringLiteral("Cladding")));
            ++pins;
        }
    if (env("SMR_STRUCT", 1) > 0.5) addStructure(p, rmax, height);
    Body bank;
    bank.id = p.newId();
    bank.kind = BodyKind::Group;
    bank.name = QStringLiteral("Control rod bank");
    bank.autoName = false;
    bank.material = boronCarbide();
    Aabb box;
    for (Body& r : rods) {
        r.id = p.newId();
        box.merge(scene::worldBounds(r, Affine{}));
        bank.children.push_back(r);
    }
    bank.pivot = box.center();
    Motion m;
    m.kind = MotionKind::Translate;
    m.delta = {0.0, 0.0, height};
    m.startTime = 0.0;
    m.endTime = p.settings.endTime;
    bank.motions.append(m);
    p.bodies.push_back(bank);
    p.tallies.append(tally(QStringLiteral("Fission rate"), QStringLiteral("fission"), {QStringLiteral("Neutron")}, 30));
    std::fprintf(stderr, "pins %d rods %zu\n", pins, rods.size());
    return p;
}

Body sourceBody(Project& p, BodyKind kind, Vec3 position, const SourceDef& def, const QString& name) {
    Body b;
    b.id = p.newId();
    b.kind = kind;
    b.transform.position = position;
    b.source = def;
    b.source.enabled = true;
    b.name = name;
    b.autoName = false;
    return b;
}

Material heu() {
    Material m;
    m.components = {{"U235", 93.71}, {"U238", 5.27}, {"U234", 1.02}};
    m.density = 18.74;
    m.percentMode = PercentMode::Weight;
    return m;
}

Project critical(bool reflected) {
    Project p;
    p.title = reflected ? QStringLiteral("Reflected HEU sphere") : QStringLiteral("Bare HEU sphere");
    p.mode = SimMode::Eigenvalue;
    p.background = vacuum();
    p.settings.particlesPerBatch = 10000;
    p.settings.batches = 150;
    p.settings.inactiveBatches = 40;
    const double r = reflected ? env("CRIT_R", 6.0) : env("CRIT_R", 8.7407);
    const double outer = r + env("CRIT_T", 4.0);
    p.bodies.push_back(primitive(p, PrimitiveKind::Sphere, {r, 0, 0, 0}, {0, 0, -r}, heu(), QStringLiteral("Fuel sphere")));
    if (reflected) {
        Body shell;
        shell.id = p.newId();
        shell.kind = BodyKind::Group;
        shell.name = QStringLiteral("Beryllium reflector");
        shell.autoName = false;
        Material be;
        be.components = {{"Be9", 100.0}};
        be.density = 1.85;
        be.thermal = {{QStringLiteral("Be9"), QStringLiteral("c_Be")}};
        shell.material = be;
        Body outerSphere = primitive(p, PrimitiveKind::Sphere, {outer, 0, 0, 0}, {0, 0, -outer}, be, QStringLiteral("Reflector outer"));
        Body hole = primitive(p, PrimitiveKind::Sphere, {r, 0, 0, 0}, {0, 0, -r}, Material{}, QStringLiteral("Reflector hole"));
        hole.material.hole = true;
        shell.children = {outerSphere, hole};
        shell.pivot = {0, 0, 0};
        p.bodies.push_back(shell);
    }
    p.tallies.append(tally(QStringLiteral("Fission rate"), QStringLiteral("fission"), {QStringLiteral("Neutron")}, 20));
    return p;
}

Project shield() {
    Project p;
    p.title = QStringLiteral("Co-60 behind a concrete wall");
    p.mode = SimMode::SteadyState;
    p.background = Material::air();
    p.settings.particlesPerBatch = static_cast<long long>(env("SH_PART", 200000));
    p.settings.batches = static_cast<int>(env("SH_BATCH", 10));
    p.settings.inactiveBatches = 0;
    SourceDef src;
    src.particle = ParticleType::Photon;
    src.intensity = 3.7e10;
    src.spectrum = SpectrumType::Emission;
    src.emissionNuclide = QStringLiteral("Co60");
    src.angle = AngleType::Isotropic;
    p.bodies.push_back(sourceBody(p, BodyKind::PointSource, {0, 0, 0}, src, QStringLiteral("Co-60 source")));
    const double wall = env("SH_WALL", 60.0);
    p.bodies.push_back(primitive(p, PrimitiveKind::Cuboid, {300, 300, wall, 0}, {0, 0, 100.0}, Material::fromPreset(QStringLiteral("Concrete, Ordinary (NBS 04)")), QStringLiteral("Concrete wall")));
    p.bodies.push_back(primitive(p, PrimitiveKind::Cuboid, {100, 100, 20, 0}, {0, 0, 100.0 + wall + 20.0}, Material::fromPreset(QStringLiteral("Water, Liquid")), QStringLiteral("Detector phantom")));
    auto& vr = p.settings.advanced.variance;
    vr.survivalBiasing = env("SH_SB", 0) > 0;
    vr.weightWindows = env("SH_WW", 0) > 0;
    vr.meshX = vr.meshY = static_cast<int>(env("SH_MXY", 12));
    vr.meshZ = static_cast<int>(env("SH_MZ", 12));
    vr.maxSplit = static_cast<int>(env("SH_SPLIT", 10));
    vr.upperRatio = env("SH_UP", 5.0);
    vr.survivalRatio = env("SH_SURV", 3.0);
    vr.maxRealizations = static_cast<int>(env("SH_REAL", 5));
    vr.updateInterval = 1;
    vr.sourceBiasing = env("SH_SRC", 1) > 0;
    vr.biasZ = 1.0;
    vr.biasHalfAngle = env("SH_ANG", 40.0);
    vr.biasFraction = env("SH_FRAC", 0.5);
    TallyDef t = tally(QStringLiteral("Dose"), QStringLiteral("dose"), {QStringLiteral("Photon")}, 20);
    p.tallies.append(t);
    return p;
}

Project decay() {
    Project p;
    p.title = QStringLiteral("Mo-99 and Tc-99m decay");
    p.mode = SimMode::Transient;
    p.background = vacuum();
    p.settings.includeDecay = true;
    p.settings.particlesPerBatch = static_cast<long long>(env("DK_PART", 200000));
    p.settings.batches = static_cast<int>(env("DK_BATCH", 10));
    p.settings.inactiveBatches = 0;
    p.settings.startTime = 0.0;
    p.settings.endTime = env("DK_END", 1.08e6);
    p.settings.timeSteps = static_cast<int>(env("DK_STEPS", 30));
    SourceDef src;
    src.particle = ParticleType::Photon;
    src.intensity = 1.0e9;
    src.spectrum = SpectrumType::Emission;
    src.emissionNuclide = QStringLiteral("Mo99");
    p.bodies.push_back(sourceBody(p, BodyKind::PointSource, {0, 0, 0}, src, QStringLiteral("Mo-99 sample")));
    Material poly;
    poly.components = {{"C", 33.33}, {"H", 66.67}};
    poly.density = 0.95;
    p.bodies.push_back(primitive(p, PrimitiveKind::Cylinder, {5.0, 5.0, 0, 0}, {20.0, 0, -2.5}, poly, QStringLiteral("Detector")));
    p.tallies.append(tally(QStringLiteral("Tc-99m window"), QStringLiteral("flux"), {QStringLiteral("Photon")}, 10, 1.2e5, 1.6e5));
    p.tallies.append(tally(QStringLiteral("Mo-99 window"), QStringLiteral("flux"), {QStringLiteral("Photon")}, 10, 7.0e5, 8.0e5));
    return p;
}

Project rutherford() {
    Project p;
    p.title = QStringLiteral("Alpha particles on a gold foil");
    p.mode = SimMode::SteadyState;
    p.lengthUnit = LengthUnit::Micrometre;
    p.background = vacuum();
    p.settings.transportIons = true;
    p.settings.ionSingleScattering = true;
    p.settings.particlesPerBatch = static_cast<long long>(env("RF_PART", 50000));
    p.settings.batches = static_cast<int>(env("RF_BATCH", 5));
    p.settings.inactiveBatches = 0;
    Material au;
    au.components = {{"Au", 100.0}};
    au.density = 19.32;
    Material si;
    si.components = {{"Si", 100.0}};
    si.density = 2.33;
    SourceDef src;
    src.particle = ParticleType::Alpha;
    src.intensity = 1.0e6;
    src.spectrum = SpectrumType::Monoenergetic;
    src.energyMeV = 5.486;
    src.beamRadius = 0.05;
    p.bodies.push_back(sourceBody(p, BodyKind::BeamSource, {0, 0, -4.0}, src, QStringLiteral("Alpha beam")));
    p.bodies.push_back(primitive(p, PrimitiveKind::Cuboid, {4.0, 4.0, 2.0e-4, 0}, {0, 0, 0}, au, QStringLiteral("Gold foil")));
    Body shell;
    shell.id = p.newId();
    shell.kind = BodyKind::Group;
    shell.name = QStringLiteral("Detector shell");
    shell.autoName = false;
    shell.material = si;
    Body outer = primitive(p, PrimitiveKind::Sphere, {6.0, 0, 0, 0}, {0, 0, -6.0}, si, QStringLiteral("Shell outer"));
    Body hole = primitive(p, PrimitiveKind::Sphere, {5.5, 0, 0, 0}, {0, 0, -5.5}, Material{}, QStringLiteral("Shell hole"));
    hole.material.hole = true;
    shell.children = {outer, hole};
    shell.pivot = {0, 0, 0};
    p.bodies.push_back(shell);
    p.tallies.append(tally(QStringLiteral("Energy deposited"), QStringLiteral("heating"), {QStringLiteral("Alpha")}, 40));
    return p;
}

void save(const Project& p, const QString& dir, const QString& name) {
    QFile f(QDir(dir).filePath(name));
    f.open(QIODevice::WriteOnly);
    f.write(QJsonDocument(p.toJson()).toJson(QJsonDocument::Indented));
    const CheckResult check = runCheck(p, nullptr, nullptr);
    for (const CheckIssue& issue : check.issues)
        if (issue.severity != CheckIssue::Severity::Info) std::fprintf(stderr, "check: %s\n", issue.message.toUtf8().constData());
    std::fprintf(stderr, "%s: %d errors\n", name.toUtf8().constData(), check.count(CheckIssue::Severity::Error));
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(keff);
    const QString dir = argc > 1 ? QString::fromUtf8(argv[1]) : QStringLiteral(".");
    const QString which = argc > 2 ? QString::fromUtf8(argv[2]) : QStringLiteral("all");
    const bool all = which == QLatin1String("all");
    if (all || which == QLatin1String("smr")) save(smr(), dir, QStringLiteral("smr.kfs"));
    if (all || which == QLatin1String("critical")) save(critical(false), dir, QStringLiteral("critical_bare.kfs"));
    if (all || which == QLatin1String("critical")) save(critical(true), dir, QStringLiteral("critical_reflected.kfs"));
    if (all || which == QLatin1String("shield")) save(shield(), dir, QStringLiteral("shield.kfs"));
    if (all || which == QLatin1String("decay")) save(decay(), dir, QStringLiteral("decay.kfs"));
    if (all || which == QLatin1String("rutherford")) save(rutherford(), dir, QStringLiteral("rutherford.kfs"));
    return 0;
}
