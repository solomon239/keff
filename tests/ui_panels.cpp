#include <QApplication>
#include <QComboBox>
#include <QScrollArea>
#include <QStandardItemModel>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/Document.h"
#include "app/PropertiesPanel.h"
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
    QApplication app(argc, argv);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    theme::apply(app);
    const int width = qEnvironmentVariableIntValue("PANEL_W") ? qEnvironmentVariableIntValue("PANEL_W") : 330;
    Project p;
    p.mode = SimMode::Transient;
    p.background = Material::air();
    Document doc(p);
    const int id = doc.addPrimitive(PrimitiveKind::Cylinder, {0, 0, 0});
    doc.editBody(id, "m", [](Body& b, Project& pr) {
        b.material = Material::fromPreset("Water, Liquid");
        b.material.thermal.append(ThermalAssignment{"H1", "c_H_in_H2O"});
        b.source.enabled = true;
        b.source.angle = AngleType::Cone;
        b.source.spectrum = SpectrumType::Discrete;
        b.source.lines = {{1.17, 0.5}, {1.33, 0.5}};
        if (qEnvironmentVariableIsSet("PANEL_PHOTON")) {
            b.source.particle = ParticleType::Photon;
            b.source.spectrum = SpectrumType::Watt;
        }
        b.source.timed = true;
        pr.assignName(b);
    });
    PropertiesPanel panel(&doc);
    panel.resize(width, 900);
    panel.show();
    wait(300);
    for (Section* s : panel.findChildren<Section*>()) s->setExpanded(true);
    wait(300);
    auto* scroll = panel.findChild<QScrollArea*>();
    QWidget* content = scroll->widget();
    content->resize(width - 14, content->sizeHint().height());
    wait(200);
    content->grab().save("/tmp/panel_full.png");
    for (QComboBox* box : panel.findChildren<QComboBox*>()) {
        if (box->findText(QStringLiteral("Watt fission")) < 0) continue;
        auto* m = qobject_cast<QStandardItemModel*>(box->model());
        std::printf("spectrum selection '%s'; Watt item enabled: %d; Single energy item enabled: %d\n", box->currentText().toUtf8().constData(),
                    int(m->item(2)->isEnabled()), int(m->item(0)->isEnabled()));
    }
    std::printf("content %dx%d minimum width %d\n", content->width(), content->height(), panel.minimumSizeHint().width());
    return 0;
}
