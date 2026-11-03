#include <QApplication>
#include <QComboBox>
#include <QEventLoop>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/ResultsPage.h"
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

    Project p;
    p.title = "Pulse";
    p.mode = SimMode::Transient;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = 4000;
    p.settings.batches = 5;
    p.settings.inactiveBatches = 0;
    p.settings.startTime = 0.0;
    p.settings.endTime = 3.0e-4;
    p.settings.timeSteps = 12;
    TallyDef flux;
    flux.name = "Neutron flux";
    flux.resolution = 16;
    p.tallies.append(flux);
    Body cube;
    cube.id = p.newId();
    cube.kind = BodyKind::Primitive;
    cube.primitive = PrimitiveKind::Cuboid;
    cube.params = {30.0, 30.0, 30.0, 0};
    cube.transform.position = {0, 0, -15.0};
    cube.material.percentMode = PercentMode::Atom;
    cube.material.densityUnit = DensityUnit::AtomPerBarnCm;
    cube.material.components = {{"H1", 0.0668}, {"O16", 0.0334}};
    cube.material.density = 0.1002;
    cube.material.thermal = {{QStringLiteral("H1"), QStringLiteral("c_H_in_H2O")}};
    cube.name = "Water";
    Motion drift;
    drift.kind = MotionKind::Translate;
    drift.delta = {6.0, 0.0, 0.0};
    drift.startTime = 0.0;
    drift.endTime = 3.0e-4;
    cube.motions.append(drift);
    p.bodies.push_back(cube);
    Body src;
    src.id = p.newId();
    src.kind = BodyKind::PointSource;
    src.name = "Pulse";
    src.source.enabled = true;
    src.source.spectrum = SpectrumType::Monoenergetic;
    src.source.energyMeV = 1.0;
    src.source.intensity = 1e9;
    src.source.timed = true;
    src.source.startTime = 0.0;
    src.source.stopTime = 1e-9;
    p.bodies.push_back(src);

    Document doc(p);
    DocumentTab tab(&doc);
    tab.resize(1500, 900);
    tab.show();
    tab.showPage(Page::Run);
    wait(300);
    tab.runPage()->startRun();
    for (int i = 0; i < 900 && !doc.results(); ++i) wait(100);
    if (!doc.results()) {
        std::printf("no results\n");
        return 1;
    }
    const auto r = doc.results();
    check(r->mode == SimMode::Transient && !r->tallies.empty() && r->tallies[0].nt == 12, "the run produced 12 time layers for the flux tally of a moving block");
    check(r->tallies[0].hi.x - r->tallies[0].lo.x > 30.5, "the tally mesh covers the whole path of the moving block");
    check(r->tallies[0].mean.size() == static_cast<std::size_t>(r->tallies[0].nx) * r->tallies[0].ny * r->tallies[0].nz * 12, "the tally array holds every time layer");
    const double span = r->tallies[0].timeHi - r->tallies[0].timeLo;
    check(std::abs(span - 3.0e-4) < 1e-12, "the time axis spans the configured 0 to 300 microseconds");
    check(r->sourceIntensity > 0.0 && std::abs(r->sourceIntensity - 1.0) < 1e-6, "the emitted total is intensity times the 1 ns window");

    wait(600);
    auto* page = tab.findChild<ResultsPage*>();
    QPushButton* mapsButton = nullptr;
    QPushButton* overviewButton = nullptr;
    QPushButton* play = nullptr;
    QSlider* timeSlider = nullptr;
    QLabel* timeLabel = nullptr;
    for (QPushButton* b : page->findChildren<QPushButton*>()) {
        if (b->text() == "Maps") mapsButton = b;
        if (b->text() == "Overview") overviewButton = b;
        if (b->text() == "Play") play = b;
    }
    for (QSlider* s : page->findChildren<QSlider*>())
        if (s->maximum() == 11) timeSlider = s;
    for (QLabel* l : page->findChildren<QLabel*>())
        if (l->text().contains("step 1 of 12")) timeLabel = l;
    check(play && timeSlider && timeLabel, "the results page has a time bar with play button, slider and label");
    if (!play || !timeSlider || !timeLabel) return 1;
    overviewButton->click();
    wait(400);
    check(!timeSlider->isVisibleTo(page), "the time bar is hidden on the overview");
    mapsButton->click();
    wait(400);
    check(timeSlider->isVisibleTo(page), "the time bar is shown on the map view");
    timeSlider->setValue(5);
    wait(300);
    check(timeLabel->text().contains("step 6 of 12"), "moving the slider updates the time label");
    tab.grab().save("/tmp/transient_maps_step6.png");
    timeSlider->setValue(0);
    wait(300);
    tab.grab().save("/tmp/transient_maps_step1.png");
    play->click();
    check(play->text() == "Pause", "pressing Play changes the button to Pause");
    wait(1300);
    const int moved = timeSlider->value();
    play->click();
    check(play->text() == "Play" && moved > 0, "playback advances through the time steps and Pause stops it");
    overviewButton->click();
    wait(400);
    tab.grab().save("/tmp/transient_overview.png");
    std::printf("TRANSIENT UI %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures;
}
