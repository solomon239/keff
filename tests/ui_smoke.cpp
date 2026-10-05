#include <QApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"
#include "data/ReferenceData.h"

using namespace keff;

namespace {

void writeIndex(const QString& dir) {
    QDir().mkpath(dir);
    QFile f(dir + "/cross_sections.xml");
    f.open(QIODevice::WriteOnly);
    QString xml = "<?xml version=\"1.0\"?>\n<cross_sections>\n";
    const auto& ref = ReferenceData::instance();
    for (const QString& sym : ref.elementSymbols())
        for (const auto& iso : ref.naturalIsotopes(sym)) {
            const QString n = sym + QString::number(iso.first);
            xml += QString("<library materials=\"%1\" path=\"neutron/%1.h5\" type=\"neutron\"/>\n").arg(n);
        }
    for (const char* n : {"U233", "U236", "Pu239", "Pu241", "Co60", "Cs137", "Am241", "C14", "H3"})
        xml += QString("<library materials=\"%1\" path=\"neutron/%1.h5\" type=\"neutron\"/>\n").arg(n);
    for (const char* n : {"c_H_in_H2O", "c_Graphite", "c_para_H"})
        xml += QString("<library materials=\"%1\" path=\"thermal/%1.h5\" type=\"thermal\"/>\n").arg(n);
    xml += "</cross_sections>\n";
    f.write(xml.toUtf8());
}

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

}

int main(int argc, char** argv) {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc, argv);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    theme::apply(app);
    const QString lib = QDir::tempPath() + "/keff_ui_lib";
    writeIndex(lib);
    NuclearLibrary::instance().load(lib);

    Project p;
    p.title = "Smoke";
    p.mode = SimMode::Transient;
    p.background = Material::air();
    p.tallies.append(TallyDef{});
    auto* doc = new Document(p);

    const int fuel = doc->addPrimitive(PrimitiveKind::Cylinder, {0, 0, 0});
    doc->editBody(fuel, "p", [](Body& b, Project& pr) {
        b.params = {4, 20, 0, 0};
        b.material = Material::fromPreset("Uranium Dioxide");
        pr.assignName(b);
    });
    const int refl = doc->addPrimitive(PrimitiveKind::Cuboid, {0, 0, -2});
    doc->editBody(refl, "p", [](Body& b, Project& pr) {
        b.params = {30, 30, 6, 0};
        b.transform.position = {0, 0, -6};
        b.material = Material::fromPreset("Water, Liquid");
        pr.assignName(b);
    });
    const int cladding = doc->addPrimitive(PrimitiveKind::Tube, {12, 0, 0});
    doc->editBody(cladding, "p", [](Body& b, Project& pr) {
        b.params = {4, 3, 15, 0};
        b.material.presetName.clear();
        b.material.components = {{"Zr", 100.0}};
        b.material.density = 6.5;
        pr.assignName(b);
    });
    const int block = doc->addPrimitive(PrimitiveKind::Cuboid, {-12, 0, 0});
    doc->editBody(block, "p", [](Body& b, Project& pr) {
        b.params = {10, 10, 10, 0};
        b.material = Material::fromPreset("Lead");
        pr.assignName(b);
    });
    const int hole = doc->addPrimitive(PrimitiveKind::Cylinder, {-12, 0, 0});
    doc->editBody(hole, "p", [](Body& b, Project& pr) {
        b.params = {2, 14, 0, 0};
        b.transform.position = {-12, 0, -2};
        b.material = Material{};
        b.material.hole = true;
        pr.assignName(b);
    });
    doc->setSelection({block, hole});
    doc->groupSelection();
    const int sphere = doc->addPrimitive(PrimitiveKind::Sphere, {0, -14, 0});
    doc->editBody(sphere, "p", [](Body& b, Project& pr) {
        b.params = {3, 0, 0, 0};
        b.material = Material::fromPreset("Beryllium");
        b.source.enabled = true;
        b.source.particle = ParticleType::Alpha;
        pr.assignName(b);
    });
    doc->addSource(BodyKind::BeamSource, {0, 14, 6});
    doc->editBody(fuel, "motion", [](Body& b, Project&) {
        Motion m;
        m.delta = {0, 0, 8};
        m.startTime = 1;
        m.endTime = 5;
        b.motions.append(m);
    });
    doc->clearSelection();

    auto* tab = new DocumentTab(doc);
    tab->resize(1500, 880);
    tab->show();
    wait(400);
    tab->viewport()->fitAll();
    wait(300);
    int failures = 0;
    auto shot = [&](const QString& name) {
        wait(250);
        const bool ok = tab->grab().save(QString("/tmp/shot_%1.png").arg(name));
        std::printf("screenshot %s %s\n", name.toUtf8().constData(), ok ? "ok" : "FAILED");
        failures += ok ? 0 : 1;
    };
    shot("build_iso");
    doc->selectOnly(fuel);
    shot("build_selected");
    doc->setSelection({fuel, sphere});
    tab->viewport()->setAlignMode(true);
    shot("build_align");
    tab->viewport()->setAlignMode(false);
    tab->viewport()->setStandardView("front");
    doc->setPlaybackTime(3.0);
    shot("build_front_t3");
    doc->setPlaybackTime(0.0);
    tab->viewport()->setStandardView("iso");
    doc->selectOnly(refl);
    shot("build_material");
    tab->showPage(Page::Setup);
    shot("setup");
    tab->showPage(Page::Run);
    tab->runPage()->runCheck();
    wait(2500);
    shot("run_check");
    std::printf("check errors=%d warnings=%d\n", tab->runPage()->lastResult().count(CheckIssue::Severity::Error),
                tab->runPage()->lastResult().count(CheckIssue::Severity::Warning));
    for (const auto& i : tab->runPage()->lastResult().issues) std::printf("  [%d] %s\n", int(i.severity), i.message.toUtf8().constData());
    tab->showPage(Page::Results);
    shot("results");

    MainWindow window;
    window.resize(1500, 900);
    window.show();
    wait(300);
    window.grab().save("/tmp/shot_welcome.png");
    std::printf(failures ? "FAILED\n" : "SMOKE OK\n");
    return failures;
}
