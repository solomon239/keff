#include <QApplication>
#include <QCheckBox>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <cstdio>

#include "app/Document.h"
#include "app/SetupPage.h"
#include "app/Widgets.h"
#include "app/Theme.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-70s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void type(QWidget* w, const QString& text) {
    for (const QChar c : text) {
        QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
        QApplication::sendEvent(QApplication::focusWidget() ? QApplication::focusWidget() : w, &press);
        QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(c));
        QApplication::sendEvent(QApplication::focusWidget() ? QApplication::focusWidget() : w, &release);
        QApplication::processEvents();
    }
}

}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    theme::apply(app);
    Project p;
    p.mode = SimMode::SteadyState;
    p.background = Material::air();
    Document doc(p);
    SetupPage page(&doc);
    page.resize(900, 700);
    page.show();
    for (auto* sec : page.findChildren<Section*>()) sec->setExpanded(true);
    wait(200);
    auto* add = page.findChildren<QPushButton*>().value(0);
    for (auto* b : page.findChildren<QPushButton*>())
        if (b->text().contains(QStringLiteral("Add Result"))) add = b;
    add->click();
    wait(100);
    auto* name = page.findChild<QLineEdit*>(QStringLiteral("setup_tallyName"));
    check(name != nullptr && name->isVisible(), "the result name field is visible after Add Result");
    name->selectAll();
    page.activateWindow();
    name->setFocus();
    wait(150);
    check(name->hasFocus(), "the name field accepts focus");
    type(name, QStringLiteral("Dose"));
    wait(100);
    check(name->hasFocus(), "the name field keeps focus while typing");
    check(name->text() == QLatin1String("Dose"), "all typed characters are kept");
    check(doc.project().tallies.value(0).name == QLatin1String("Dose"), "the project holds the typed name");
    auto* photon = page.findChild<QCheckBox*>(QString(), Qt::FindChildrenRecursively);
    QCheckBox* box = nullptr;
    for (auto* c : page.findChildren<QCheckBox*>()) if (c->text() == QLatin1String("Photon")) box = c;
    check(box != nullptr, "the Photon checkbox exists");
    (void)photon;
    QScrollArea* scroll = page.findChild<QScrollArea*>();
    scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum() / 2);
    wait(50);
    const int before = scroll->verticalScrollBar()->value();
    const bool wasChecked = box->isChecked();
    box->click();
    wait(100);
    check(box->isChecked() != wasChecked, "the checkbox toggles");
    check(scroll->verticalScrollBar()->value() == before, "toggling a particle does not move the scroll position");
    check(name->isVisible(), "the editor stays visible after a particle toggle");
    std::printf(failures ? "SETUP EDIT FAILED (%d)\n" : "SETUP EDIT OK\n", failures);
    return failures ? 1 : 0;
}
