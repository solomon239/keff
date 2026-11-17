#include <QApplication>
#include <QCheckBox>
#include <QEventLoop>
#include <QPushButton>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <atomic>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/ResultsPage.h"
#include "app/Theme.h"
#include "app/Widgets.h"
#include "data/NuclearLibrary.h"
#include "model/Validator.h"
#include "transport/Simulation.h"

using namespace keff;

namespace {

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-84s %s\n", what, ok ? "OK" : "FAIL");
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
    const int w = qEnvironmentVariableIntValue("KEFF_W") > 0 ? qEnvironmentVariableIntValue("KEFF_W") : 1500;
    const int h = qEnvironmentVariableIntValue("KEFF_H") > 0 ? qEnvironmentVariableIntValue("KEFF_H") : 900;
    const QString tag = qEnvironmentVariable("KEFF_TAG", "wide");

    Project proj;
    proj.title = "Electron beam in water";
    proj.mode = SimMode::SteadyState;
    proj.background = Material{};
    proj.background.components = {{"H1", 100.0}};
    proj.background.density = 1e-12;
    proj.settings.particlesPerBatch = 3000;
    proj.settings.batches = 10;
    proj.settings.inactiveBatches = 0;
    proj.settings.transportElectrons = true;
    TallyDef t;
    t.name = "Energy deposition";
    t.score = "heating";
    t.particles = QStringList{particleName(ParticleType::Electron), QStringLiteral("Photon")};
    t.resolution = 40;
    proj.tallies.append(t);
    Body tank;
    tank.id = proj.newId();
    tank.kind = BodyKind::Primitive;
    tank.primitive = PrimitiveKind::Cuboid;
    tank.params = {6.0, 6.0, 8.0, 0};
    tank.transform.position = {0, 0, -4.0};
    tank.material.components = {{"H1", 66.7}, {"O16", 33.3}};
    tank.material.density = 1.0;
    tank.name = "Water tank";
    proj.bodies.push_back(tank);
    Body src;
    src.id = proj.newId();
    src.kind = BodyKind::BeamSource;
    src.name = "Electron beam";
    src.transform.position = {0, 0, -3.9};
    src.source.direction = {0, 0, 1};
    src.source.enabled = true;
    src.source.particle = ParticleType::Electron;
    src.source.spectrum = SpectrumType::Monoenergetic;
    src.source.energyMeV = 10.0;
    src.source.intensity = 1.0;
    src.source.beamRadius = 0.3;
    proj.bodies.push_back(src);

    std::atomic<bool> noCancel{false};
    auto errors = [&](const Project& p, const char* needle) {
        bool found = false;
        for (const CheckIssue& i : runCheck(p, nullptr, &noCancel).issues)
            if (i.severity == CheckIssue::Severity::Error && (!needle || i.message.contains(QString::fromUtf8(needle)))) {
                found = true;
                std::printf("   finding: %s\n", i.message.toUtf8().constData());
            }
        return found;
    };
    check(!errors(proj, nullptr), "the run check accepts an electron beam with Transport electrons on");
    Project off = proj;
    off.settings.transportElectrons = false;
    check(errors(off, "Transport electrons"), "the run check asks for Transport electrons when it is off");

    QString message;
    QStringList warnings;
    auto model = transport::TransportModel::build(proj, transport::TransportOptions{}, &message, &warnings, nullptr);
    check(model != nullptr, "the model builds");
    if (!model) return 1;
    transport::RunCallbacks cb;
    auto results = std::make_shared<transport::SimulationResults>(transport::runSimulation(proj, *model, cb));
    check(results->ok && results->tallies.size() == 2, "the run produces a photon and an electron deposition result");

    Document doc(proj);
    doc.setResults(results);
    DocumentTab tab(&doc);
    tab.resize(w, h);
    tab.show();
    tab.showPage(Page::Setup);
    wait(400);
    QCheckBox* electrons = nullptr;
    for (QCheckBox* b : tab.findChildren<QCheckBox*>())
        if (b->text().startsWith("Transport electrons")) electrons = b;
    check(electrons != nullptr && electrons->isChecked() && electrons->isEnabled(), "Setup shows the Transport electrons option, checked and enabled for a fixed-source run");
    for (Section* sec : tab.findChildren<Section*>())
        if (sec->isVisibleTo(&tab)) sec->setExpanded(sec->findChildren<QCheckBox*>().contains(electrons));
    wait(400);
    tab.grab().save("/tmp/charged_setup_" + tag + ".png");
    tab.showPage(Page::Results);
    wait(300);
    auto* page = tab.findChild<ResultsPage*>();
    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "Maps") b->click();
    wait(500);
    int electronBoxes = 0;
    for (QCheckBox* b : page->findChildren<QCheckBox*>())
        if (b->text() == particleName(ParticleType::Electron)) ++electronBoxes;
    check(electronBoxes > 0, "the results viewer offers an Electron particle choice");
    tab.grab().save("/tmp/charged_results_" + tag + ".png");
    std::printf("CHARGED UI %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
