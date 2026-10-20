#include <QApplication>
#include <QDir>
#include <QScrollBar>
#include <QSettings>
#include <QSurfaceFormat>
#include "app/Theme.h"
#include "data/NuclearLibrary.h"
#include <QScrollArea>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/Document.h"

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
    const QString prefix = argc > 1 ? QString::fromUtf8(argv[1]) : QStringLiteral("/tmp/variance_setup");
    Document* doc = new Document(Project{});
    doc->addPrimitive(PrimitiveKind::Sphere, {0, 0, 0});
    auto* tab = new DocumentTab(doc);
    tab->resize(qEnvironmentVariableIntValue("KEFF_W") > 0 ? qEnvironmentVariableIntValue("KEFF_W") : 1280, qEnvironmentVariableIntValue("KEFF_H") > 0 ? qEnvironmentVariableIntValue("KEFF_H") : 760);
    tab->show();
    wait(300);
    tab->showPage(Page::Setup);
    wait(300);
    int failures = 0;
    for (Section* s : tab->findChildren<Section*>()) {
        if (s->isVisible()) s->setExpanded(true);
    }
    doc->edit(QStringLiteral("enable"), [](Project& p) {
        p.settings.advanced.variance.survivalBiasing = true;
        p.settings.advanced.variance.weightWindows = true;
        p.settings.advanced.temperatureMethod = TemperatureMethod::Interpolation;
        p.settings.advanced.dbrc = true;
    });
    wait(300);
    const Project& p = doc->project();
    if (!p.settings.advanced.variance.weightWindows) {
        std::printf("FAIL settings not stored\n");
        ++failures;
    }
    const QJsonObject json = p.toJson();
    const Project round = Project::fromJson(json);
    if (!round.settings.advanced.variance.survivalBiasing || round.settings.advanced.temperatureMethod != TemperatureMethod::Interpolation || !round.settings.advanced.dbrc) {
        std::printf("FAIL settings do not survive a save and load\n");
        ++failures;
    }
    QScrollArea* scroll = nullptr;
    for (QScrollArea* a : tab->findChildren<QScrollArea*>())
        if (a->isVisible() && a->verticalScrollBar()->maximum() > 0 && (!scroll || a->verticalScrollBar()->maximum() > scroll->verticalScrollBar()->maximum())) scroll = a;
    for (int i = 0; i < 4; ++i) {
        if (scroll) scroll->verticalScrollBar()->setValue(i == 0 ? 0 : scroll->verticalScrollBar()->maximum() * i / 3);
        wait(250);
        const bool ok = tab->grab().save(QString("%1_%2.png").arg(prefix).arg(i));
        std::printf("screenshot %d %s\n", i, ok ? "ok" : "FAILED");
        failures += ok ? 0 : 1;
    }
    std::printf(failures ? "VARIANCE UI FAILED\n" : "VARIANCE UI PASSED\n");
    return failures ? 1 : 0;
}
