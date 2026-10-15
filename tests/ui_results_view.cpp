#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEventLoop>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cmath>
#include <cstdio>

#include "app/CutawayView.h"
#include "app/DocumentTab.h"
#include "app/PlotWidget.h"
#include "app/ResultsPage.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"
#include "transport/Field.h"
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

void click(QWidget* w, const QPoint& p) {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(p), w->mapToGlobal(QPointF(p)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(p), w->mapToGlobal(QPointF(p)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    QApplication::sendEvent(w, &release);
}

Project makeProject() {
    Project proj;
    proj.title = "Water cube";
    proj.mode = SimMode::SteadyState;
    proj.background = Material{};
    proj.background.components = {{"H1", 100.0}};
    proj.background.density = 1e-12;
    proj.settings.particlesPerBatch = 4000;
    proj.settings.batches = 20;
    proj.settings.inactiveBatches = 0;
    TallyDef t;
    t.name = "Flux";
    t.score = "flux";
    t.particles = QStringList{QStringLiteral("Neutron"), QStringLiteral("Photon")};
    t.resolution = 24;
    t.energyGroups = 4;
    t.energyMinEv = 1e-3;
    t.energyMaxEv = 2e7;
    proj.tallies.append(t);
    TallyDef h;
    h.name = "Neutron flux";
    h.score = "flux";
    h.resolution = 24;
    proj.tallies.append(h);
    Body cube;
    cube.id = proj.newId();
    cube.kind = BodyKind::Primitive;
    cube.primitive = PrimitiveKind::Cuboid;
    cube.params = {20.0, 20.0, 20.0, 0};
    cube.transform.position = {0, 0, -10.0};
    cube.material.components = {{"H1", 66.7}, {"O16", 33.3}};
    cube.material.density = 0.8;
    cube.name = "Water cube";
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

QLabel* labelNamed(QWidget* root, const char* name) { return root->findChild<QLabel*>(name); }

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
    const int width = qEnvironmentVariableIntValue("KEFF_W") ? qEnvironmentVariableIntValue("KEFF_W") : 1500;
    const int height = qEnvironmentVariableIntValue("KEFF_H") ? qEnvironmentVariableIntValue("KEFF_H") : 900;
    const QString tag = qEnvironmentVariable("KEFF_TAG", "interface");

    Project p = makeProject();
    QString message;
    QStringList warnings;
    auto model = transport::TransportModel::build(p, transport::TransportOptions{}, &message, &warnings, nullptr);
    check(model != nullptr, "the model builds");
    if (!model) return 1;
    transport::RunCallbacks cb;
    auto results = std::make_shared<transport::SimulationResults>(transport::runSimulation(p, *model, cb));
    check(results->ok, "the run completes");

    Document doc(p);
    doc.setResults(results);
    DocumentTab tab(&doc);
    tab.resize(width, height);
    tab.show();
    tab.showPage(Page::Results);
    wait(300);
    auto* page = tab.findChild<ResultsPage*>();
    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "Maps") b->click();
    wait(400);

    QCheckBox* outlineBox = nullptr;
    for (QCheckBox* b : page->findChildren<QCheckBox*>())
        if (b->text() == "Show model outlines" && b->isVisibleTo(page)) outlineBox = b;
    check(outlineBox != nullptr && outlineBox->isEnabled() && !outlineBox->toolTip().isEmpty(), "the maps view offers an enabled outline toggle with a tooltip");

    auto* slice = page->findChild<SliceView*>();
    QLabel* sliceReadout = labelNamed(page, "sliceReadout");
    check(slice && sliceReadout, "the maps view has a value readout");
    transport::FieldRequest request;
    request.name = "Flux";
    request.particles = QStringList{QStringLiteral("Neutron"), QStringLiteral("Photon")};
    request.group = -1;
    const transport::Field field = transport::extractField(*results, request);
    check(field.ok, "the reference field is available");

    const QFontMetrics fm(slice->font());
    const double left = fm.horizontalAdvance(QStringLiteral("-0.0000e+00")) + fm.height() + 14;
    const double right = fm.horizontalAdvance(QStringLiteral("-0.0000e+00")) + 40;
    const double areaW = slice->width() - left - right, areaH = slice->height() - 12 - fm.height() * 2 - 16;
    const QPoint centre(int(left + areaW / 2.0 + 0.5), int(12 + areaH / 2.0 + 0.5));
    click(slice, centre);
    wait(200);
    const QString text = sliceReadout->text();
    std::printf("slice readout: %s\n", text.toUtf8().constData());
    check(text.contains("Voxel") && text.contains("relative error"), "clicking a map cell fills the readout");
    const QRegularExpression voxelRx("Voxel \\((\\d+), (\\d+), (\\d+)\\)");
    const auto vm = voxelRx.match(text);
    bool indexed = vm.hasMatch();
    double expected = 0.0, expectedSigma = 0.0;
    if (indexed) {
        const int ix = vm.captured(1).toInt(), iy = vm.captured(2).toInt(), iz = vm.captured(3).toInt();
        check(ix == field.nx / 2 && iz == field.nz / 2, "the clicked cell is the centre cell of the mid-plane slice");
        const std::size_t bin = (std::size_t(ix) * field.ny + iy) * field.nz + iz;
        expected = field.mean[bin];
        expectedSigma = field.stdev[bin];
    }
    const QRegularExpression meanRx("Mean ([0-9eE+.-]+) · σ ([0-9eE+.-]+) · relative error ([0-9.]+)");
    const auto mm = meanRx.match(text);
    check(mm.hasMatch() && expected > 0.0 && std::abs(mm.captured(1).toDouble() - expected) <= 2e-5 * expected, "the displayed mean equals the field value of that voxel");
    check(mm.hasMatch() && expected > 0.0 && std::abs(mm.captured(2).toDouble() - expectedSigma) <= 5e-3 * expectedSigma, "the displayed standard deviation equals the field value");
    check(mm.hasMatch() && expected > 0.0 && std::abs(mm.captured(3).toDouble() - 100.0 * expectedSigma / expected) <= 0.006, "the relative error is sigma over mean");
    check(text.contains("Neutron + Photon") && text.contains("All energies"), "the readout names the particles and the energy group");
    tab.grab().save(QString("/tmp/%1_results_map_plain.png").arg(tag));

    outlineBox->setChecked(true);
    wait(300);
    tab.grab().save(QString("/tmp/%1_results_map_outline.png").arg(tag));
    QComboBox* planeBox = nullptr;
    for (QComboBox* c : page->findChildren<QComboBox*>())
        if (c->count() == 3 && c->itemText(0).startsWith("XY")) planeBox = c;
    if (planeBox) planeBox->setCurrentIndex(1);
    wait(300);
    tab.grab().save(QString("/tmp/%1_results_map_outline_xz.png").arg(tag));
    if (planeBox) planeBox->setCurrentIndex(0);

    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "3D Cutaway") b->click();
    wait(500);
    auto* cutaway = page->findChild<CutawayView*>();
    QLabel* cutReadout = labelNamed(page, "cutReadout");
    check(cutaway && cutReadout && cutaway->outlinesVisible(), "the outline toggle carries over to the 3D view");
    QComboBox* cutAxis = nullptr;
    for (QComboBox* c : page->findChildren<QComboBox*>())
        if (c->count() == 4 && c->itemText(0).startsWith("No cut")) cutAxis = c;
    check(cutAxis != nullptr, "the cut direction list is available");
    if (cutAxis) cutAxis->setCurrentIndex(0);
    wait(300);

    const VoxelPick direct = cutaway->pickVoxel(QPoint(cutaway->width() / 2, cutaway->height() / 2));
    check(direct.valid, "a ray through the centre of the 3D view hits a voxel");
    click(cutaway, QPoint(cutaway->width() / 2, cutaway->height() / 2));
    wait(300);
    const QString cutText = cutReadout->text();
    std::printf("cutaway readout: %s\n", cutText.toUtf8().constData());
    const auto cm = voxelRx.match(cutText);
    check(cm.hasMatch(), "clicking the 3D view fills the readout");
    if (cm.hasMatch() && direct.valid) {
        check(cm.captured(1).toInt() == direct.ix && cm.captured(2).toInt() == direct.iy && cm.captured(3).toInt() == direct.iz, "the readout shows the voxel that the pick returned");
        const std::size_t bin = (std::size_t(direct.ix) * field.ny + direct.iy) * field.nz + direct.iz;
        check(field.mean[bin] > 0.0, "the picked voxel has a non-zero score, as the renderer only draws those");
        const auto cmm = meanRx.match(cutText);
        check(cmm.hasMatch() && std::abs(cmm.captured(1).toDouble() - field.mean[bin]) <= 2e-5 * field.mean[bin], "the 3D readout mean equals the field value");
    }
    check(cutaway->pickedVoxel().valid, "the picked voxel is marked in the view");
    tab.grab().save(QString("/tmp/%1_results_cutaway_outline_nocut.png").arg(tag));

    if (cutAxis) cutAxis->setCurrentIndex(3);
    wait(500);
    tab.grab().save(QString("/tmp/%1_results_cutaway_outline_cut.png").arg(tag));
    const VoxelPick onCut = cutaway->pickVoxel(QPoint(cutaway->width() / 2, cutaway->height() / 2));
    check(onCut.valid, "with a cut, the centre ray still hits a voxel");

    outlineBox->setChecked(false);
    wait(200);
    check(!cutaway->outlinesVisible(), "switching the toggle off hides the outlines in the 3D view");


    {
        Project q = makeProject();
        q.settings.particlesPerBatch = 3000;
        q.settings.batches = 6;
        q.tallies.resize(1);
        q.tallies[0].energyGroups = 1;
        q.tallies[0].particles = QStringList{QStringLiteral("Neutron")};
        q.tallies[0].resolution = 40;
        Body cyl;
        cyl.id = q.newId();
        cyl.kind = BodyKind::Primitive;
        cyl.primitive = PrimitiveKind::Cylinder;
        cyl.params = {6.0, 14.0, 0, 0};
        cyl.transform.position = {26.0, 0.0, -10.0};
        cyl.material.components = {{"H1", 66.7}, {"O16", 33.3}};
        cyl.material.density = 1.0;
        cyl.name = "Water cylinder";
        q.bodies.push_back(cyl);
        QString m2;
        QStringList w2;
        auto model2 = transport::TransportModel::build(q, transport::TransportOptions{}, &m2, &w2, nullptr);
        check(model2 != nullptr, "the two-body model builds");
        if (model2) {
            transport::RunCallbacks cb2;
            auto r2 = std::make_shared<transport::SimulationResults>(transport::runSimulation(q, *model2, cb2));
            Document doc2(q);
            doc2.setResults(r2);
            DocumentTab tab2(&doc2);
            tab2.resize(width, height);
            tab2.show();
            tab2.showPage(Page::Results);
            wait(300);
            auto* page2 = tab2.findChild<ResultsPage*>();
            for (QPushButton* b : page2->findChildren<QPushButton*>())
                if (b->text() == "Maps") b->click();
            for (QCheckBox* b : page2->findChildren<QCheckBox*>())
                if (b->text() == "Show model outlines" && b->isVisibleTo(page2)) b->setChecked(true);
            wait(500);
            page2->findChild<SliceView*>()->grab().save(QString("/tmp/%1_two_body_slice_xy.png").arg(tag));
            for (QComboBox* c : page2->findChildren<QComboBox*>())
                if (c->count() == 3 && c->itemText(0).startsWith("XY")) c->setCurrentIndex(1);
            wait(400);
            page2->findChild<SliceView*>()->grab().save(QString("/tmp/%1_two_body_slice_xz.png").arg(tag));
            for (QPushButton* b : page2->findChildren<QPushButton*>())
                if (b->text() == "3D Cutaway") b->click();
            wait(600);
            page2->findChild<CutawayView*>()->grab().save(QString("/tmp/%1_two_body_cutaway.png").arg(tag));
            for (QComboBox* c : page2->findChildren<QComboBox*>())
                if (c->count() == 4 && c->itemText(0).startsWith("No cut")) c->setCurrentIndex(3);
            wait(600);
            page2->findChild<CutawayView*>()->grab().save(QString("/tmp/%1_two_body_cutaway_cut.png").arg(tag));
            tab2.grab().save(QString("/tmp/%1_two_body_tab.png").arg(tag));
        }
    }

    PlotWidget plot;
    plot.resize(520, 300);
    QVector<PlotSeries> series(1);
    series[0].name = "Pulse";
    series[0].color = QColor(0x5b, 0x9b, 0xf0);
    for (int k = 0; k < 8; ++k) series[0].points.append(QPointF(k, std::pow(10.0, 5.0 - k)));
    plot.setSeries(series);
    plot.setAxisLabels("Time (ms)", "Integral over the mesh");
    plot.setTitle("Total over the mesh in each time step");
    plot.show();
    wait(100);
    const QImage linear = plot.grab().toImage();
    plot.setLogY(true);
    wait(100);
    const QImage logarithmic = plot.grab().toImage();
    linear.save(QString("/tmp/%1_plot_linear.png").arg(tag));
    logarithmic.save(QString("/tmp/%1_plot_log.png").arg(tag));
    check(linear != logarithmic, "the logarithmic axis changes the plot");
    int bluePixelsRows = 0;
    for (int y = 40; y < logarithmic.height() - 50; ++y) {
        bool row = false;
        for (int x = 60; x < logarithmic.width() - 20 && !row; ++x) {
            const QColor c = logarithmic.pixelColor(x, y);
            if (std::abs(c.red() - 0x5b) < 20 && std::abs(c.green() - 0x9b) < 20 && std::abs(c.blue() - 0xf0) < 20) row = true;
        }
        bluePixelsRows += row;
    }
    int linearRows = 0;
    for (int y = 40; y < linear.height() - 50; ++y) {
        bool row = false;
        for (int x = 60; x < linear.width() - 20 && !row; ++x) {
            const QColor c = linear.pixelColor(x, y);
            if (std::abs(c.red() - 0x5b) < 20 && std::abs(c.green() - 0x9b) < 20 && std::abs(c.blue() - 0xf0) < 20) row = true;
        }
        linearRows += row;
    }
    std::printf("plot line spans %d pixel rows on a log axis, %d on a linear axis\n", bluePixelsRows, linearRows);
    check(bluePixelsRows > 0 && bluePixelsRows >= linearRows, "a seven-decade decay occupies the full height on the log axis");

    std::printf(failures == 0 ? "INTERFACE RESULTS UI PASSED (0 failures)\n" : "INTERFACE RESULTS UI FAILED (%d failures)\n", failures);
    return failures == 0 ? 0 : 1;
}
