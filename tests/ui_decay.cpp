#include <QApplication>
#include <QDir>
#include <QEventLoop>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/KTimePlot.h"
#include "app/ResultsPage.h"
#include "app/SimulationRunner.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"

using namespace keff;

namespace {

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-90s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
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
    NuclearLibrary::instance().load(qEnvironmentVariable("KEFF_TEST_DATA"));
    const QString outDir = qEnvironmentVariable("KEFF_SHOT_DIR", QStringLiteral("/tmp"));
    const QString tag = qEnvironmentVariable("KEFF_SHOT_TAG", QStringLiteral("decay"));
    const int width = qEnvironmentVariable("KEFF_W", QStringLiteral("1500")).toInt();
    const int height = qEnvironmentVariable("KEFF_H", QStringLiteral("900")).toInt();

    Project p;
    p.title = "Reflector approach";
    p.mode = SimMode::Eigenvalue;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = 2000;
    p.settings.batches = 20;
    p.settings.inactiveBatches = 5;
    p.settings.startTime = 0.0;
    p.settings.endTime = 6.0;
    p.settings.timeSteps = 6;
    TallyDef flux;
    flux.name = "Neutron flux";
    flux.resolution = 16;
    p.tallies.append(flux);
    Body fuel;
    fuel.id = p.newId();
    fuel.kind = BodyKind::Primitive;
    fuel.primitive = PrimitiveKind::Sphere;
    fuel.params = {8.741, 0, 0, 0};
    fuel.transform.position = {0, 0, -8.741};
    fuel.material.percentMode = PercentMode::Atom;
    fuel.material.densityUnit = DensityUnit::AtomPerBarnCm;
    fuel.material.components = {{"U235", 0.04479}, {"U238", 0.002498}, {"U234", 0.000463}};
    fuel.material.density = 0.04479 + 0.002498 + 0.000463;
    fuel.name = "Fuel";
    p.bodies.push_back(fuel);
    Body slab;
    slab.id = p.newId();
    slab.kind = BodyKind::Primitive;
    slab.primitive = PrimitiveKind::Cuboid;
    slab.params = {12.0, 60.0, 60.0, 0};
    slab.transform.position = {44.0, 0, -30.0};
    slab.material.percentMode = PercentMode::Atom;
    slab.material.densityUnit = DensityUnit::AtomPerBarnCm;
    slab.material.components = {{"U238", 0.0478}};
    slab.material.density = 0.0478;
    slab.name = "Reflector";
    Motion approach;
    approach.kind = MotionKind::Translate;
    approach.delta = {-28.0, 0.0, 0.0};
    approach.startTime = 0.0;
    approach.endTime = 6.0;
    slab.motions.append(approach);
    p.bodies.push_back(slab);

    check(SimulationRunner::unsupportedReason(p).isEmpty(), "an eigenvalue project with a moving part is accepted by the run guard");

    Document doc(p);
    DocumentTab tab(&doc);
    tab.resize(width, height);
    tab.show();
    tab.showPage(Page::Run);
    wait(300);
    tab.runPage()->startRun();
    for (int i = 0; i < 1500 && !doc.results(); ++i) wait(100);
    const auto r = doc.results();
    if (!r) {
        for (QListWidget* l : tab.findChildren<QListWidget*>())
            for (int i = 0; i < l->count(); ++i) std::printf("%s\n", l->item(i)->text().toUtf8().constData());
        std::printf("no results\n");
        return 1;
    }
    check(r->mode == SimMode::Eigenvalue && r->kSteps.size() == 6, "the run produced one k-effective per time step");
    check(!r->tallies.empty() && r->tallies[0].nt == 6, "the flux tally has six time layers");
    wait(800);
    auto* page = tab.findChild<ResultsPage*>();
    auto* plot = page->findChild<KTimePlot*>();
    check(plot && plot->isVisibleTo(page), "the k(t) plot is visible on the overview");
    QPushButton* overview = nullptr;
    QPushButton* maps = nullptr;
    QSlider* slider = nullptr;
    for (QPushButton* b : page->findChildren<QPushButton*>()) {
        if (b->text() == "Overview") overview = b;
        if (b->text() == "Maps") maps = b;
    }
    for (QSlider* s : page->findChildren<QSlider*>())
        if (s->maximum() == 5) slider = s;
    check(overview && maps && slider, "overview, maps and the time slider exist");
    if (!overview || !maps || !slider) return 1;
    overview->click();
    wait(500);
    tab.grab().save(QDir(outDir).filePath(QStringLiteral("%1_overview.png").arg(tag)));
    maps->click();
    wait(400);
    slider->setValue(4);
    wait(400);
    tab.grab().save(QDir(outDir).filePath(QStringLiteral("%1_maps_step5.png").arg(tag)));
    tab.showPage(Page::Setup);
    wait(500);
    tab.grab().save(QDir(outDir).filePath(QStringLiteral("%1_setup.png").arg(tag)));
    std::printf("TIMEDEP UI %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures;
}
