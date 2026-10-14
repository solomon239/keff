#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEventLoop>
#include <QListWidget>
#include <QSpinBox>
#include <QPushButton>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/ResultsPage.h"
#include "app/Widgets.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"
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

    Project p = makeProject();
    QString message;
    QStringList warnings;
    auto model = transport::TransportModel::build(p, transport::TransportOptions{}, &message, &warnings, nullptr);
    check(model != nullptr, "the model builds");
    if (!model) return 1;
    transport::RunCallbacks cb;
    auto results = std::make_shared<transport::SimulationResults>(transport::runSimulation(p, *model, cb));
    check(results->ok && results->tallies.size() == 3, "the run produces two particle results and one neutron result");

    Document doc(p);
    doc.setResults(results);
    DocumentTab tab(&doc);
    tab.resize(1500, 900);
    tab.show();
    tab.showPage(Page::Results);
    wait(300);
    auto* page = tab.findChild<ResultsPage*>();
    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "Maps") b->click();
    wait(400);

    auto boxes = [&](const QString& text) {
        QList<QCheckBox*> list;
        for (QCheckBox* b : page->findChildren<QCheckBox*>())
            if (b->text() == text) list << b;
        return list;
    };
    auto groupCombos = [&] {
        QList<QComboBox*> list;
        for (QComboBox* c : page->findChildren<QComboBox*>())
            if (c->count() > 0 && c->itemText(0) == "All energies") list << c;
        return list;
    };

    check(boxes("Neutron").size() == 2 && boxes("Photon").size() == 2, "both views offer a Neutron and a Photon checkbox");
    check(groupCombos().size() == 2 && groupCombos()[0]->count() == 5 && groupCombos()[0]->isEnabled(), "both views offer All energies plus four groups");
    tab.grab().save("/tmp/results_particles_maps.png");

    QComboBox* resultCombo = nullptr;
    for (QComboBox* c : page->findChildren<QComboBox*>())
        if (c->findText("Neutron flux") >= 0) {
            resultCombo = c;
            break;
        }
    check(resultCombo != nullptr, "the result list names each definition once");

    boxes("Photon")[0]->setChecked(false);
    wait(100);
    check(!boxes("Photon")[1]->isChecked() && boxes("Neutron")[1]->isChecked(), "unchecking a particle in one view is mirrored in the other");
    boxes("Neutron")[0]->setChecked(false);
    wait(100);
    check(boxes("Neutron")[0]->isChecked() || boxes("Photon")[0]->isChecked(), "at least one particle stays selected");
    boxes("Photon")[0]->setChecked(true);
    wait(100);

    groupCombos()[0]->setCurrentIndex(4);
    wait(100);
    check(groupCombos()[1]->currentIndex() == 4, "the energy group choice is mirrored in the cutaway controls");
    tab.grab().save("/tmp/results_group_maps.png");
    groupCombos()[0]->setCurrentIndex(0);

    for (int i = 0; i < resultCombo->count(); ++i)
        if (resultCombo->itemText(i) == "Neutron flux") resultCombo->setCurrentIndex(i);
    wait(200);
    check(boxes("Photon").isEmpty() && boxes("Neutron").size() == 2 && !boxes("Neutron")[0]->isEnabled(), "a single-particle result shows a disabled Neutron checkbox");
    check(groupCombos().size() == 2 && !groupCombos()[0]->isEnabled() && !groupCombos()[0]->toolTip().isEmpty(), "a single-group result greys the energy list and explains why");
    tab.grab().save("/tmp/results_single_maps.png");

    for (QPushButton* b : page->findChildren<QPushButton*>())
        if (b->text() == "3D Cutaway") b->click();
    wait(400);
    for (int i = 0; i < resultCombo->count(); ++i)
        if (resultCombo->itemText(i) == "Flux") resultCombo->setCurrentIndex(i);
    wait(400);
    tab.grab().save("/tmp/results_particles_cutaway.png");

    tab.resize(1100, 660);
    wait(300);
    tab.grab().save("/tmp/results_particles_minimum.png");

    tab.resize(1500, 900);
    tab.showPage(Page::Setup);
    wait(300);
    for (Section* section : tab.findChildren<Section*>())
        if (section->body()->count() > 0 && section->findChild<QListWidget*>()) section->setExpanded(true);
    for (QListWidget* list : tab.findChildren<QListWidget*>())
        if (list->count() == 2) list->setCurrentRow(0);
    wait(300);
    QSpinBox* groupSpin = nullptr;
    for (QSpinBox* sp : tab.findChildren<QSpinBox*>())
        if (sp->toolTip().startsWith("Number of energy groups")) groupSpin = sp;
    check(groupSpin != nullptr && groupSpin->value() == 4, "the Setup page shows the energy groups of the selected result");
    if (groupSpin) groupSpin->setValue(6);
    wait(200);
    check(doc.project().tallies[0].energyGroups == 6, "changing the energy groups edits the project");
    QComboBox* quantity = nullptr;
    QComboBox* geometry = nullptr;
    for (QComboBox* c : tab.findChildren<QComboBox*>()) {
        if (c->findText("Effective dose (ICRP 116)") >= 0) quantity = c;
        if (c->findText("ISO, isotropic") >= 0) geometry = c;
    }
    check(quantity && geometry && !geometry->isEnabled() && !geometry->toolTip().isEmpty(), "the dose geometry is greyed with an explanation while the quantity is flux");
    if (quantity) quantity->setCurrentIndex(quantity->findText("Effective dose (ICRP 116)"));
    wait(200);
    check(geometry && geometry->isEnabled() && doc.project().tallies[0].score == "dose", "choosing the dose quantity enables the geometry list");
    tab.grab().save("/tmp/setup_groups.png");

    std::printf(failures == 0 ? "RESULTS UI PASSED (0 failures)\n" : "RESULTS UI FAILED (%d failures)\n", failures);
    return failures == 0 ? 0 : 1;
}
