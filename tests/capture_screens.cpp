#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QMenuBar>
#include <QPushButton>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/CutawayView.h"
#include "app/DocumentTab.h"
#include "app/MainWindow.h"
#include "app/ResultsPage.h"
#include "app/RunPage.h"
#include "app/Widgets.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"

using namespace keff;

namespace {

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void clickButton(QWidget* root, const QString& text) {
    for (QPushButton* b : root->findChildren<QPushButton*>())
        if (b->text() == text) {
            b->click();
            return;
        }
}

}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("KEFF"));
    QApplication::setApplicationName(QStringLiteral("KEFF"));
    QApplication::setApplicationVersion(QStringLiteral("0.5.1"));
    theme::apply(app);
    NuclearLibrary::instance().autoDetect();

    const QString out = QString::fromLocal8Bit(argv[2]);
    QDir().mkpath(out);
    MainWindow window;
    window.resize(1600, 1240);
    window.show();
    window.openPath(QString::fromLocal8Bit(argv[1]));
    wait(1500);
    auto* tab = window.findChild<DocumentTab*>();
    if (!tab) return 1;

    tab->showPage(Page::Build);
    wait(800);
    window.grab().save(out + "/build.png");
    tab->showPage(Page::Setup);
    wait(800);
    {
        const auto sections = tab->findChildren<Section*>();
        for (int i = 0; i < sections.size() && i < 4; ++i) sections[i]->setExpanded(true);
    }
    wait(600);
    window.grab().save(out + "/setup.png");
    tab->showPage(Page::Run);
    wait(600);
    tab->runPage()->runCheck();
    wait(1500);
    window.grab().save(out + "/check.png");
    tab->runPage()->startRun();
    wait(2600);
    window.grab().save(out + "/run.png");
    for (int i = 0; i < 3000 && !tab->document()->results(); ++i) wait(100);
    if (!tab->document()->results()) return 1;
    wait(1000);
    tab->showPage(Page::Results);
    wait(1200);
    window.grab().save(out + "/results.png");
    auto* page = tab->findChild<ResultsPage*>();
    clickButton(page, "Maps");
    wait(1200);
    window.grab().save(out + "/maps.png");
    clickButton(page, "3D Cutaway");
    wait(2500);
    {
        QComboBox* cutAxis = nullptr;
        for (QComboBox* c : page->findChildren<QComboBox*>())
            if (c->findText("No cut") >= 0) cutAxis = c;
        if (cutAxis) cutAxis->setCurrentIndex(2);
        wait(1500);
    }
    window.grab().save(out + "/cutaway.png");
    auto trigger = [&](const QString& label) {
        for (QAction* a : window.findChildren<QAction*>())
            if (a->text().remove('&').startsWith(label)) {
                a->trigger();
                return true;
            }
        return false;
    };
    QTimer::singleShot(2500, [&] {
        if (QWidget* dlg = QApplication::activeModalWidget()) {
            dlg->grab().save(out + "/tutorials.png");
            dlg->close();
        }
    });
    trigger("Tutorials");
    wait(500);
    trigger("Interactive Reactor Model");
    wait(2500);
    window.grab().save(out + "/reactor.png");
    std::printf("screenshots written to %s\n", out.toUtf8().constData());
    return 0;
}
