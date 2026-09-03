#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <cstdio>

#include "data/NuclearLibrary.h"
#include "data/ReferenceData.h"
#include "model/Material.h"
#include "model/Project.h"
#include "model/Scene.h"
#include "model/Validator.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-58s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

bool near(double a, double b, double tol = 1e-6) { return std::abs(a - b) <= tol * std::max(1.0, std::abs(b)); }

void writeIndex(const QString& dir) {
    QDir().mkpath(dir);
    QFile f(dir + "/cross_sections.xml");
    f.open(QIODevice::WriteOnly);
    QString xml = "<?xml version=\"1.0\"?>\n<cross_sections>\n";
    for (const char* n : {"H1", "H2", "C12", "C13", "O16", "O17", "U235", "U238", "Pu239", "Fe54", "Fe56", "Fe57", "Fe58"})
        xml += QString("<library materials=\"%1\" path=\"neutron/%1.h5\" type=\"neutron\"/>\n").arg(n);
    for (const char* n : {"c_H_in_H2O", "c_Graphite", "c_Si28_in_SiO2", "c_para_H"})
        xml += QString("<library materials=\"%1\" path=\"thermal/%1.h5\" type=\"thermal\"/>\n").arg(n);
    xml += "</cross_sections>\n";
    f.write(xml.toUtf8());
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString dir = QDir::tempPath() + "/keff_test_lib";
    writeIndex(dir);

    auto& lib = NuclearLibrary::instance();
    check(lib.load(dir), "library index loads");
    check(lib.hasNuclide("U235") && !lib.hasNuclide("U236"), "library nuclide lookup");
    check(lib.thermalTablesFor("H").contains("c_H_in_H2O") && lib.thermalTablesFor("H").contains("c_para_H"), "thermal table matching (H)");
    check(lib.thermalTablesFor("Si") == QStringList{"c_Si28_in_SiO2"}, "thermal table matching (Si28 variant)");
    check(lib.thermalTablesFor("C") == QStringList{"c_Graphite"}, "thermal table matching (graphite)");

    const ReferenceData& ref = ReferenceData::instance();
    check(ref.presets().size() == 411, "411 preset materials loaded");
    check(ref.naturalIsotopes("U").size() >= 2, "natural uranium isotopes present");

    QVector<FormulaEntry> entries;
    QString err;
    check(parseFormula("12C 1, 1H 2", &entries, &err) && entries.size() == 2 && entries[0].species == "C12" &&
              entries[1].species == "H1" && near(entries[1].count, 2),
          "formula list form: 12C 1, 1H 2");
    check(parseFormula("H2O", &entries, &err) && entries.size() == 2 && near(entries[0].count, 2) && near(entries[1].count, 1),
          "formula compact form: H2O");
    check(parseFormula("Ca(OH)2", &entries, &err) && entries.size() == 3 && near(entries[1].count, 2), "formula parentheses: Ca(OH)2");
    check(parseFormula("235U 1 16O 2", &entries, &err) && entries[0].species == "U235", "formula isotopes: 235U 1 16O 2");
    check(!parseFormula("Xx2", &entries, &err), "formula rejects unknown element");

    Material water;
    water.input = CompositionInput::Formula;
    water.formula = "H2O";
    water.density = 1.0;
    ResolvedMaterial r = resolveMaterial(water);
    check(r.ok, "water resolves");
    double hAtom = 0, oAtom = 0;
    for (const auto& n : r.nuclides) {
        if (n.name.startsWith("H")) hAtom += n.atomFraction;
        if (n.name.startsWith("O")) oAtom += n.atomFraction;
    }
    check(near(hAtom, 2.0 / 3.0, 1e-9) && near(oAtom, 1.0 / 3.0, 1e-9), "water atom fractions 2:1");
    check(near(r.atomDensity, 0.100, 0.01), "water atom density ~0.1003 atoms/b-cm");
    check(!r.warnings.isEmpty() || r.nuclides.size() >= 3, "natural expansion respects library contents");

    Material wt;
    wt.percentMode = PercentMode::Weight;
    wt.components = {{"U235", 50.0}, {"U238", 50.0}};
    wt.density = 19.0;
    r = resolveMaterial(wt);
    check(r.ok && near(r.nuclides[0].weightFraction + r.nuclides[1].weightFraction, 1.0, 1e-9), "weight percent resolves");
    check(r.ok && r.nuclides[0].name == "U235" && r.nuclides[0].atomFraction > 0.5, "weight 50/50 U235/U238 has more U235 atoms");
    check(near(r.massDensity, 19.0, 1e-9), "mass density preserved");

    Material atomDensity;
    atomDensity.components = {{"Fe", 100.0}};
    atomDensity.density = 0.085;
    atomDensity.densityUnit = DensityUnit::AtomPerBarnCm;
    r = resolveMaterial(atomDensity);
    check(r.ok && r.nuclides.size() == 4 && near(r.massDensity, 0.085 * r.meanAtomicMass / 0.602214076, 1e-9), "natural Fe, atom/b-cm density");

    Material bad;
    bad.components = {{"Zz", 100.0}};
    bad.density = 1.0;
    check(!resolveMaterial(bad).ok, "unknown species rejected");

    Material preset = Material::fromPreset("Uranium Dioxide");
    check(preset.isAssigned() && resolveMaterial(preset).ok, "preset 'Uranium Dioxide' resolves");
    check(Material::air().isAssigned(), "default air material from presets");

    Project p;
    p.mode = SimMode::Transient;
    Body a;
    a.id = p.newId();
    a.kind = BodyKind::Primitive;
    a.primitive = PrimitiveKind::Cuboid;
    a.params = primitives::defaultParams(a.primitive);
    a.material = Material::fromPreset("Uranium Dioxide");
    p.assignName(a);
    check(a.name == "Uranium Dioxide(1)", "auto name [composition](no.)");
    Motion m;
    m.delta = {0, 0, 10};
    m.startTime = 1;
    m.endTime = 3;
    a.motions.append(m);
    p.bodies.push_back(a);
    const QJsonDocument doc(p.toJson());
    const Project q = Project::fromJson(QJsonDocument::fromJson(doc.toJson()).object());
    check(q.bodies.size() == 1 && q.bodies[0].name == a.name && q.bodies[0].motions.size() == 1 &&
              q.bodies[0].material.components.size() == a.material.components.size(),
          "project JSON round trip");
    const Affine mid = scene::motionAffine(q.bodies[0], 2.0);
    check(near(mid.translation.z, 5.0), "motion halfway at mid-interval");

    Body mirrored = a;
    mirrored.transform.position = {10, 0, 0};
    mirrored.transform.euler = {0, 0, 30};
    const Aabb before = scene::worldBounds(mirrored, Affine{});
    scene::mirrorAbout(mirrored, 0, 0.0, Affine{});
    const Aabb after = scene::worldBounds(mirrored, Affine{});
    check(near(after.center().x, -before.center().x, 1e-9) && near(after.size().x, before.size().x, 1e-9), "mirror reflects bounds about plane");

    Body group;
    group.kind = BodyKind::Group;
    group.pivot = {5, 5, 5};
    group.transform.euler = {0, 0, 90};
    group.transform.position = {3, 0, 0};
    Body child = a;
    child.transform.position = {2, 0, 0};
    group.children.push_back(child);
    const Aabb groupBounds = scene::worldBounds(group, Affine{});
    Body baked = child;
    scene::bakeIntoChild(baked, group);
    const Aabb bakedBounds = scene::worldBounds(baked, Affine{});
    check(near(groupBounds.lo.x, bakedBounds.lo.x, 1e-9) && near(groupBounds.hi.y, bakedBounds.hi.y, 1e-9) &&
              near(groupBounds.lo.z, bakedBounds.lo.z, 1e-9),
          "ungroup bake preserves world placement");

    Body hole = child;
    hole.material = Material{};
    hole.material.hole = true;
    hole.transform.position = {0, 0, 4};
    hole.params = {2, 2, 20, 0};
    Body solid = child;
    solid.transform.position = {0, 0, 0};
    solid.params = {10, 10, 10, 0};
    Body g2;
    g2.kind = BodyKind::Group;
    g2.children = {solid, hole};
    Region region;
    check(scene::compileRegion(g2, Affine{}, &region), "group region compiles");
    check(region.contains({4, 4, 5}) && !region.contains({0, 0, 5}), "hole subtracts from solid in group");

    Project vp;
    vp.mode = SimMode::SteadyState;
    vp.background = Material::air();
    vp.tallies.append(TallyDef{});
    Body a1;
    a1.id = vp.newId();
    a1.kind = BodyKind::Primitive;
    a1.primitive = PrimitiveKind::Cuboid;
    a1.params = {10, 10, 10, 0};
    a1.material = Material::fromPreset("Lead");
    vp.assignName(a1);
    vp.bodies.push_back(a1);
    Body a2 = a1;
    a2.id = vp.newId();
    a2.transform.position = {5, 0, 0};
    vp.assignName(a2);
    vp.bodies.push_back(a2);
    Body a3 = a1;
    a3.id = vp.newId();
    a3.transform.position = {40, 0, 0};
    a3.material = Material{};
    vp.assignName(a3);
    vp.bodies.push_back(a3);
    Body h = a1;
    h.id = vp.newId();
    h.transform.position = {80, 0, 0};
    h.material = Material{};
    h.material.hole = true;
    vp.assignName(h);
    vp.bodies.push_back(h);
    CheckResult cr = runCheck(vp, nullptr, nullptr);
    bool overlap = false, nomat = false, strayHole = false, nosource = false;
    for (const auto& i : cr.issues) {
        overlap |= i.message.contains("overlap by about");
        nomat |= i.message.contains("has no material");
        strayHole |= i.message.contains("is a hole that is not grouped");
        nosource |= i.message.contains("No source is defined");
    }
    check(overlap, "validator finds overlapping bodies");
    check(nomat, "validator finds body without material");
    check(strayHole, "validator warns about ungrouped hole");
    check(nosource, "validator requires a source in steady state");
    double volume = 0;
    for (const auto& i : cr.issues)
        if (i.message.contains("overlap by about")) volume = i.message.section("about ", 1, 1).section(' ', 0, 0).toDouble();
    check(near(volume, 500.0, 0.05), "overlap volume estimate ~500 cm3");
    vp.bodies[1].transform.position = {10, 0, 0};
    cr = runCheck(vp, nullptr, nullptr);
    bool stillOverlap = false;
    for (const auto& i : cr.issues) stillOverlap |= i.message.contains("overlap by about");
    check(!stillOverlap, "touching bodies are not reported as overlapping");

    std::printf(failures ? "FAILED (%d)\n" : "ALL PASSED\n", failures);
    return failures;
}
