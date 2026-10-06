#include <QApplication>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include <QPushButton>
#include <QComboBox>
#include <QSlider>
#include <QLabel>
#include "app/DocumentTab.h"
#include "app/CutawayView.h"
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
    const QString dataPath = qEnvironmentVariable("KEFF_TEST_DATA");
    NuclearLibrary::instance().load(dataPath);

    Project p;
    p.title = "Godiva";
    p.mode = SimMode::Eigenvalue;
    p.background = Material{};
    p.background.components = {{"H1", 100.0}};
    p.background.density = 1e-12;
    p.settings.particlesPerBatch = 8000;
    p.settings.batches = 80;
    p.settings.inactiveBatches = 20;
    TallyDef flux;
    flux.resolution = 40;
    p.tallies.append(flux);
    TallyDef fission;
    fission.name = "Fission rate";
    fission.score = "fission";
    fission.resolution = 40;
    p.tallies.append(fission);
    Document doc(p);
    const int id = doc.addPrimitive(PrimitiveKind::Sphere, {0, 0, 0});
    doc.editBody(id, "godiva", [](Body& b, Project& pr) {
        b.params = {8.7407, 0, 0, 0};
        b.material.percentMode = PercentMode::Weight;
        b.material.components = {{"U234", 1.02}, {"U235", 93.71}, {"U238", 5.27}};
        b.material.density = 18.74;
        b.name = "Godiva sphere";
        b.autoName = false;
    });
    DocumentTab tab(&doc);
    tab.resize(1500, 900);
    tab.show();
    tab.showPage(Page::Run);
    wait(300);
    tab.grab().save("/tmp/run_idle.png");
    tab.runPage()->startRun();
    wait(1200);
    tab.grab().save("/tmp/run_live.png");
    for (int i = 0; i < 600 && !doc.results(); ++i) wait(100);
    if (!doc.results()) {
        std::printf("no results\n");
        return 1;
    }
    const auto r = doc.results();
    std::printf("k = %.5f +- %.5f, histories %lld, %.1f s, tallies %zu\n", r->kCombined.mean, r->kCombined.stdev, r->totalHistories, r->seconds, r->tallies.size());
    for (const auto& t : r->tallies) {
        const double voxel = (t.hi.x - t.lo.x) / t.nx * (t.hi.y - t.lo.y) / t.ny * (t.hi.z - t.lo.z) / t.nz;
        double integral = 0;
        for (double v : t.mean) integral += v * voxel;
        std::printf("tally %s: n=%dx%dx%d integral=%.5f\n", t.def.name.toUtf8().constData(), t.nx, t.ny, t.nz, integral);
        if (t.def.name == "Fission rate") {
            std::printf("profile along x (iy=iz=mid):");
            for (int ix = 0; ix < t.nx; ix += 2) std::printf(" %.2e", t.mean[(size_t(ix) * t.ny + t.ny / 2) * t.nz + t.nz / 2]);
            std::printf("\n");
        }
    }
    wait(500);
    tab.grab().save("/tmp/results_overview.png");
    tab.showPage(Page::Results);
    wait(300);
    tab.grab().save("/tmp/results_overview.png");
    auto* page = tab.findChild<ResultsPage*>();
    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "Maps") b->click();
    wait(300);
    if (auto* combo = page->findChild<QComboBox*>()) combo->setCurrentIndex(1);
    wait(300);
    if (auto* sl = page->findChild<QSlider*>()) std::printf("slider value=%d range=%d..%d\n", sl->value(), sl->minimum(), sl->maximum());
    for (QLabel* l : page->findChildren<QLabel*>()) if (l->text().startsWith("Z =") || l->text().startsWith("X =") || l->text().startsWith("Y =")) std::printf("label: %s\n", l->text().toUtf8().constData());
    tab.grab().save("/tmp/results_maps.png");

    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "3D Cutaway") b->click();
    wait(400);
    auto* view = page->findChild<CutawayView*>();
    std::printf("cutaway view present: %d, has volume: %d\n", view != nullptr, view ? int(view->hasVolume()) : 0);
    QComboBox* cutAxis = nullptr;
    QSlider* cutOffset = nullptr;
    QPushButton* faceButton = nullptr;
    for (QComboBox* c : page->findChildren<QComboBox*>())
        if (c->findText("No cut") >= 0) cutAxis = c;
    for (QSlider* sl : page->findChildren<QSlider*>())
        if (sl->maximum() == 1000) cutOffset = sl;
    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "Face the Cut") faceButton = b;
    std::printf("no cut: offset slider enabled %d, align button enabled %d\n", int(cutOffset && cutOffset->isEnabled()), int(faceButton && faceButton->isEnabled()));
    const QImage whole = view->renderImage();
    whole.save("/tmp/cutaway_whole.png");
    cutAxis->setCurrentIndex(2);
    wait(400);
    std::printf("cut across Y: offset slider enabled %d, align button enabled %d\n", int(cutOffset->isEnabled()), int(faceButton->isEnabled()));
    const QImage half = view->renderImage();
    half.save("/tmp/cutaway_half.png");
    cutOffset->setValue(250);
    wait(400);
    const QImage quarter = view->renderImage();
    quarter.save("/tmp/cutaway_quarter.png");
    faceButton->click();
    wait(400);
    view->renderImage().save("/tmp/cutaway_face.png");
    auto countColourful = [](const QImage& img) {
        long n = 0;
        for (int y = 0; y < img.height(); y += 2)
            for (int x = 0; x < img.width(); x += 2) {
                const QColor c = img.pixelColor(x, y);
                if (std::max({c.red(), c.green(), c.blue()}) - std::min({c.red(), c.green(), c.blue()}) > 90) ++n;
            }
        return n;
    };
    long diff = 0;
    for (int y = 0; y < half.height(); y += 2)
        for (int x = 0; x < half.width(); x += 2)
            if (half.pixel(x, y) != quarter.pixel(x, y)) ++diff;
    std::printf("coloured pixels: whole %ld, half %ld, quarter %ld; pixels changed by moving the cut %ld\n", countColourful(whole), countColourful(half), countColourful(quarter), diff);
    const bool ok = view->hasVolume() && countColourful(whole) > 200 && countColourful(half) > 200 && diff > 200 && cutOffset->isEnabled() && faceButton->isEnabled();
    std::printf("CUTAWAY %s\n", ok ? "OK" : "FAIL");
    tab.grab().save("/tmp/results_cutaway.png");
    tab.resize(1100, 560);
    wait(500);
    const int viewWidth = view->width(), viewHeight = view->height();
    std::printf("minimum size: cutaway view %dx%d, controls fit: %d\n", viewWidth, viewHeight, int(viewWidth >= 500 && viewHeight >= 300));
    tab.grab().save("/tmp/results_cutaway_min.png");
    return ok && viewWidth >= 500 && viewHeight >= 300 ? 0 : 1;
}
