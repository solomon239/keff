#include <QApplication>
#include <QCheckBox>
#include <QScrollArea>
#include <QDir>
#include <QScreen>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/MainWindow.h"
#include "app/PropertiesPanel.h"
#include "app/SetupPage.h"
#include "app/Theme.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-66s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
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

    MainWindow window;
    const int reqW = qEnvironmentVariableIntValue("KEFF_W") ? qEnvironmentVariableIntValue("KEFF_W") : 1280;
    const int reqH = qEnvironmentVariableIntValue("KEFF_H") ? qEnvironmentVariableIntValue("KEFF_H") : 720;
    window.resize(reqW, reqH);
    window.show();
    wait(400);
    std::printf("shown\n"); std::fflush(stdout);
    const WId before = window.winId();
    QWindow* handleBefore = window.windowHandle();
    window.grab().save("/tmp/win_welcome.png");

    window.createProject(SimMode::Eigenvalue, "Untitled");
    wait(600);
    const WId after = window.winId();
    check(window.windowHandle() == handleBefore && before == after, "opening the first project keeps the same native window");

    window.createProject(SimMode::Transient, "Second");
    wait(400);
    check(window.windowHandle() == handleBefore && before == window.winId(), "opening a second project keeps the same native window");

    auto* tab = qobject_cast<DocumentTab*>(window.findChildren<DocumentTab*>().last());
    tab->document()->addPrimitive(PrimitiveKind::TriangularPrism, {0, 0, 0});
    const int cyl = tab->document()->addPrimitive(PrimitiveKind::Cylinder, {16, 0, 0});
    tab->document()->editBody(cyl, "m", [](Body& b, Project& p) { b.material = Material::fromPreset("Uranium Dioxide"); p.assignName(b); });
    tab->document()->addPrimitive(PrimitiveKind::Cuboid, {-16, 0, 0});
    tab->document()->editBody(cyl, "src", [](Body& b, Project&) { b.source.enabled = true; if (qEnvironmentVariableIsSet("WINDOW_PHOTON")) b.source.particle = ParticleType::Photon; });
    if (qEnvironmentVariableIsSet("WINDOW_PHOTON")) tab->document()->edit("mode", [](Project& p) { p.mode = SimMode::SteadyState; }, -1);
    tab->document()->selectOnly(cyl);
    tab->viewport()->fitAll();
    wait(300);
    auto* props = tab->findChild<PropertiesPanel*>();
    int open = 0;
    for (Section* sec : props->sections()) open += sec->isExpanded();
    check(open == 0, "every property section starts collapsed");
    window.grab().save("/tmp/win_collapsed.png");
    wait(300);
    window.grab().save("/tmp/win_build.png");
    for (Section* sec : props->findChildren<Section*>()) sec->setExpanded(true);
    wait(300);
    window.grab().save("/tmp/win_expanded.png");
    const int need = props->minimumSizeHint().width();
    std::printf("properties minimum width with everything open: %d (panel minimum 330)\n", need);
    check(need <= 330, "expanded property content fits the narrowest panel");
    for (Section* sec : props->findChildren<Section*>()) sec->setExpanded(false);
    tab->showPage(Page::Setup);
    wait(300);
    auto* setupPage = tab->findChild<SetupPage*>();
    window.grab().save("/tmp/win_setup_collapsed.png");
    for (Section* sec : setupPage->findChildren<Section*>()) sec->setExpanded(true);
    wait(300);
    {
        QCheckBox* brems = nullptr;
        for (QCheckBox* box : setupPage->findChildren<QCheckBox*>())
            if (box->text().contains(QStringLiteral("bremsstrahlung"))) brems = box;
        check(brems != nullptr, "setup page has the bremsstrahlung option");
        if (brems) {
            const bool photon = qEnvironmentVariableIsSet("WINDOW_PHOTON");
            check(brems->isEnabled() == photon, photon ? "bremsstrahlung option is enabled for a photon fixed-source model" : "bremsstrahlung option is greyed out without a photon source");
            check(!brems->toolTip().isEmpty(), "bremsstrahlung option has a tooltip");
            if (auto* sa = setupPage->findChild<QScrollArea*>()) sa->ensureWidgetVisible(brems, 0, 120);
            wait(200);
        }
    }
    window.grab().save(qEnvironmentVariableIsSet("WINDOW_PHOTON") ? "/tmp/win_setup_photon.png" : "/tmp/win_setup.png");
    check(setupPage->minimumSizeHint().width() <= 700, "expanded setup content has a small minimum width");
    tab->showPage(Page::Run);
    tab->runPage()->runCheck();
    wait(1500);
    window.grab().save("/tmp/win_run.png");
    tab->showPage(Page::Build);
    wait(200);
    std::printf("window %dx%d (requested %dx%d)\n", window.width(), window.height(), reqW, reqH);
    check(window.width() <= reqW + 2 && window.height() <= reqH + 2, "window honours the requested size (no forced growth)");
    const QRect w = window.rect();
    for (QWidget* child : tab->findChildren<QWidget*>()) {
        if (!child->isVisible()) continue;
        const QRect r(child->mapTo(&window, QPoint(0, 0)), child->size());
        if (child->objectName().startsWith("panel_") && !w.contains(r)) {
            std::printf("outside window: %s %d,%d %dx%d\n", child->objectName().toUtf8().constData(), r.x(), r.y(), r.width(), r.height());
            ++failures;
        }
    }
    std::printf(failures ? "FAILED (%d)\n" : "WINDOW OK\n", failures);
    return failures;
}
