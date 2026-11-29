#include <QApplication>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/HelpDialog.h"
#include "app/LibraryDialog.h"
#include "app/MainWindow.h"
#include "app/SettingsDialog.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-84s %s\n", what, ok ? "OK" : "FAIL");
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
    const QString tag = qEnvironmentVariable("KEFF_TAG", "interface");
    const QString d71 = qEnvironmentVariable("KEFF_TEST_DATA");
    const QString d80 = qEnvironmentVariable("KEFF_TEST_DATA80");
    NuclearLibrary::instance().load(d71);

    MainWindow window;
    const int w = qEnvironmentVariableIntValue("KEFF_W") ? qEnvironmentVariableIntValue("KEFF_W") : 1280;
    const int h = qEnvironmentVariableIntValue("KEFF_H") ? qEnvironmentVariableIntValue("KEFF_H") : 720;
    window.resize(w, h);
    window.show();
    window.createProject(SimMode::Eigenvalue, "Screens");
    wait(500);
    auto* tab = window.findChildren<DocumentTab*>().last();
    tab->document()->addPrimitive(PrimitiveKind::Cylinder, {0, 0, 0});
    tab->document()->addPrimitive(PrimitiveKind::Cuboid, {16, 0, 0});
    tab->viewport()->fitAll();
    wait(300);
    window.grab().save(QString("/tmp/%1_build_cm.png").arg(tag));
    tab->document()->edit("units", [](Project& p) { p.lengthUnit = LengthUnit::Inch; });
    tab->document()->selectOnly(tab->document()->project().bodies[0].id);
    wait(400);
    window.grab().save(QString("/tmp/%1_build_inch.png").arg(tag));
    tab->document()->undoStack()->undo();
    wait(200);

    SettingsDialog settings(&window);
    settings.show();
    wait(300);
    QLabel* verdict = settings.findChild<QLabel*>("libraryVerdictSummary");
    check(verdict && verdict->text().contains("unusable"), "Settings shows the library verdict for the sparse test library");
    check(settings.findChild<QPushButton*>("inspectLibrary") != nullptr, "Settings has an Inspect Library button");
    settings.grab().save(QString("/tmp/%1_settings.png").arg(tag));
    settings.close();

    {
        LibraryDialog dialog(d71, &window);
        dialog.show();
        wait(300);
        check(dialog.visibleRows() == 423, "the neutron list shows all 423 indexed nuclides");
        dialog.setSearch("U23");
        wait(100);
        check(dialog.visibleRows() >= 2, "the search narrows the list");
        dialog.table()->setCurrentCell(0, 0);
        wait(200);
        check(dialog.detailText().contains("not in the folder") || dialog.detailText().contains("Temperatures"), "selecting a row shows its details");
        dialog.setSearch("U235");
        wait(100);
        dialog.table()->setCurrentCell(0, 0);
        wait(200);
        check(dialog.detailText().contains("294K"), "U235 in the VII.1 test library lists its 294K temperature");
        dialog.grab().save(QString("/tmp/%1_library_v71.png").arg(tag));
        dialog.setSearch("");
        dialog.setFilter(3);
        wait(200);
        check(dialog.visibleRows() == dialog.report().broken(), "the Problems filter lists exactly the broken entries");
        dialog.grab().save(QString("/tmp/%1_library_v71_problems.png").arg(tag));
    }
    if (!d80.isEmpty()) {
        LibraryDialog dialog(d80, &window);
        dialog.show();
        wait(300);
        dialog.setFilter(3);
        dialog.setSearch("U23");
        wait(200);
        bool u235 = false, u238 = false;
        for (int r = 0; r < dialog.table()->rowCount(); ++r) {
            const QString name = dialog.table()->item(r, 0)->text();
            const QString state = dialog.table()->item(r, 3)->text();
            if (name == "U235" && state == "Git LFS placeholder") u235 = true;
            if (name == "U238" && state == "Git LFS placeholder") u238 = true;
        }
        check(u235 && u238, "the VIII.0 folder lists U235 and U238 as Git LFS placeholders");
        dialog.setSearch("U235");
        wait(100);
        dialog.table()->setCurrentCell(0, 0);
        wait(200);
        check(dialog.detailText().contains("Git LFS"), "the detail text explains the placeholder");
        dialog.grab().save(QString("/tmp/%1_library_v80_broken.png").arg(tag));
    }
    {
        HelpDialog help(&window, "Transient mode");
        help.show();
        wait(200);
        check(help.browser()->toPlainText().contains("Transient"), "the help dialog opens on the topic of the project mode");
        help.grab().save(QString("/tmp/%1_help.png").arg(tag));
    }
    window.grab().save(QString("/tmp/%1_main_end.png").arg(tag));
    std::printf(failures == 0 ? "INTERFACE UI SCREENS PASSED\n" : "INTERFACE UI SCREENS FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
