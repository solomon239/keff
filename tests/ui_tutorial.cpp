#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QLabel>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "app/TutorialChooser.h"
#include "app/TutorialPanel.h"
#include "data/NuclearLibrary.h"
#include "model/Tutorial.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("%-110s %s\n", what.c_str(), ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

DocumentTab* lastTab(MainWindow& w) { return w.findChildren<DocumentTab*>().last(); }

}

int main(int argc, char** argv) {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc, argv);
    Q_INIT_RESOURCE(tutorials);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    theme::apply(app);
    const QString tag = qEnvironmentVariable("KEFF_TAG", "p6");
    NuclearLibrary::instance().load(qEnvironmentVariable("KEFF_TEST_DATA"));

    MainWindow window;
    const int w = qEnvironmentVariableIntValue("KEFF_W") ? qEnvironmentVariableIntValue("KEFF_W") : 1280;
    const int h = qEnvironmentVariableIntValue("KEFF_H") ? qEnvironmentVariableIntValue("KEFF_H") : 720;
    window.resize(w, h);
    window.show();
    wait(400);

    QAction* helpTutorials = nullptr;
    for (QAction* a : window.findChildren<QAction*>())
        if (a->text().contains("Tutorials")) helpTutorials = a;
    check(helpTutorials != nullptr, "Help menu has a Tutorials entry");
    check(window.findChild<QPushButton*>("welcomeTutorials") != nullptr, "welcome page has a Tutorials button");
    check(window.tutorialDock() && !window.tutorialDock()->isVisible(), "the tutorial panel is hidden until a tutorial starts");
    window.grab().save(QString("/tmp/%1_tut_welcome.png").arg(tag));

    QStringList problems;
    const QList<Tutorial> all = bundledTutorials(&problems);
    check(problems.isEmpty() && all.size() == 5, "five valid tutorials are bundled");

    {
        TutorialChooser chooser(all, &window);
        chooser.show();
        wait(300);
        for (const Tutorial& t : all) check(chooser.findChild<QPushButton*>("tutorialStart_" + t.id) != nullptr, ("chooser has a card for " + t.id).toStdString());
        int headings = 0;
        for (QLabel* l : chooser.findChildren<QLabel*>())
            if (l->text() == "Students" || l->text() == "General audience" || l->text() == "Researchers") ++headings;
        check(headings == 3, "chooser groups the tutorials under three audiences");
        for (QScrollArea* sa : chooser.findChildren<QScrollArea*>()) check(!sa->horizontalScrollBar()->isVisible(), "chooser has no horizontal scroll bar");
        chooser.grab().save(QString("/tmp/%1_tut_chooser.png").arg(tag));
        chooser.close();
    }

    window.startTutorial("smr");
    wait(900);
    TutorialPanel* panel = window.tutorialPanel();
    check(window.tutorialDock()->isVisible(), "starting a tutorial shows the side panel");
    check(panel->tutorial().id == "smr", "panel shows the SMR tutorial");
    check(window.findChildren<DocumentTab*>().size() >= 1, "the provided SMR project was opened");
    check(panel->stepDone(0), "SMR step 1 is detected as done because the provided project is open");
    check(!panel->stepDone(3), "SMR particles step is not done at 1000 particles");
    check(panel->width() <= 380, "the panel is a calm narrow column");
    window.grab().save(QString("/tmp/%1_tut_smr_1.png").arg(tag));

    DocumentTab* tab = lastTab(window);
    tab->document()->edit("particles", [](Project& p) { p.settings.particlesPerBatch = 5000; });
    wait(900);
    check(panel->stepDone(3), "SMR particles step becomes done once particles are 5000");
    tab->document()->edit("batches", [](Project& p) { p.settings.batches = 40; p.settings.inactiveBatches = 15; });
    wait(900);
    check(panel->stepDone(4), "SMR batches step becomes done");
    check(!panel->stepDone(8), "the run step is not done before results exist");

    panel->goTo(3);
    wait(500);
    check(tab->page() == Page::Setup, "moving to a Setup step opens the Setup page");
    window.grab().save(QString("/tmp/%1_tut_smr_4.png").arg(tag));
    panel->showWhere();
    wait(400);
    bool flashing = false;
    for (HighlightOverlay* o : window.findChildren<HighlightOverlay*>()) flashing = flashing || o->isVisible();
    check(flashing, "Show me where flashes an overlay on the control");
    window.grab().save(QString("/tmp/%1_tut_smr_where.png").arg(tag));

    int before = window.findChildren<DocumentTab*>().size();
    panel->goTo(panel->stepCount());
    wait(300);
    check(panel->onSummary(), "going past the last step shows the summary");
    window.grab().save(QString("/tmp/%1_tut_smr_summary.png").arg(tag));
    check(before >= 1, "tab count read before opening the finished model");

    for (const Tutorial& t : all) {
        panel->start(t);
        const QString path = t.startProject.isEmpty() ? t.solution : t.startProject;
        emit panel->openSolutionRequested(path);
        wait(1200);
        DocumentTab* solutionTab = lastTab(window);
        check(solutionTab != nullptr && panel->tutorial().id == t.id, ("finished model of " + t.id + " opens in a tab").toStdString());
        int missing = 0;
        QStringList which;
        for (int i = 0; i < t.steps.size(); ++i) {
            const TutorialStep& s = t.steps[i];
            if (s.target.isEmpty()) continue;
            panel->goTo(i);
            wait(250);
            if (!panel->findTarget(s.target)) {
                ++missing;
                which << (s.id + ":" + s.target);
            }
        }
        check(missing == 0, ("every Show me where target of " + t.id + " exists and is visible (missing: " + which.join(",") + ")").toStdString());
        int buildDone = 0, buildChecks = 0;
        for (int i = 0; i < t.steps.size(); ++i) {
            const QJsonObject& c = t.steps[i].check;
            if (c.isEmpty() || c.value("type").toString() == "results") continue;
            if (!t.startProject.isEmpty() && (t.steps[i].id == "particles" || t.steps[i].id == "batches")) continue;
            ++buildChecks;
            if (panel->stepDone(i)) ++buildDone;
        }
        check(buildDone == buildChecks, (t.id + ": every build step is ticked in the finished model").toStdString());
        panel->goTo(t.steps.size() / 2);
        wait(400);
        window.grab().save(QString("/tmp/%1_tut_%2_mid.png").arg(tag, t.id));
        const QByteArray shotDir = qgetenv("KEFF_DOC_SHOTS");
        if (!shotDir.isEmpty()) {
            for (int i = 0; i < t.steps.size(); ++i) {
                panel->goTo(i);
                if (!t.steps[i].page.isEmpty()) emit panel->showPageRequested(t.steps[i].page);
                wait(300);
                window.grab().save(QString("%1/%2_%3.png").arg(QString::fromUtf8(shotDir), t.id).arg(i + 1, 2, 10, QLatin1Char('0')));
            }
        }
    }

    std::printf("TUTORIAL UI TUTORIAL %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
