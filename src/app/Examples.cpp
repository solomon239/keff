#include "app/Examples.h"

namespace keff::examples {

namespace {

Material vacuum() {
    Material m;
    m.components = {{"H1", 100.0}};
    m.density = 1.0e-12;
    return m;
}

Project sphere(const QString& title, double radius, const Material& material, const QString& bodyName) {
    Project p;
    p.title = title;
    p.mode = SimMode::Eigenvalue;
    p.background = vacuum();
    p.settings.particlesPerBatch = 20000;
    p.settings.batches = 220;
    p.settings.inactiveBatches = 40;
    TallyDef flux;
    flux.resolution = 40;
    p.tallies.append(flux);
    TallyDef fission;
    fission.name = QStringLiteral("Fission rate");
    fission.score = QStringLiteral("fission");
    fission.resolution = 40;
    p.tallies.append(fission);
    Body b;
    b.id = p.newId();
    b.kind = BodyKind::Primitive;
    b.primitive = PrimitiveKind::Sphere;
    b.params = {radius, 0, 0, 0};
    b.material = material;
    b.name = bodyName;
    b.autoName = false;
    p.bodies.push_back(b);
    return p;
}

}

QStringList names() {
    return {QStringLiteral("Godiva: bare highly enriched uranium sphere"), QStringLiteral("Jezebel: bare plutonium sphere")};
}

Project build(const QString& name) {
    if (name.startsWith(QStringLiteral("Godiva"))) {
        Material m;
        m.percentMode = PercentMode::Weight;
        m.components = {{"U234", 1.02}, {"U235", 93.71}, {"U238", 5.27}};
        m.density = 18.74;
        return sphere(QStringLiteral("Godiva"), 8.7407, m, QStringLiteral("HEU sphere"));
    }
    Material m;
    m.percentMode = PercentMode::Atom;
    m.components = {{"Pu239", 3.7047e-2}, {"Pu240", 1.7512e-3}, {"Pu241", 1.1674e-4}, {"Ga", 1.3752e-3}};
    m.density = 4.0290e-2;
    m.densityUnit = DensityUnit::AtomPerBarnCm;
    return sphere(QStringLiteral("Jezebel"), 6.385, m, QStringLiteral("Plutonium sphere"));
}

}
