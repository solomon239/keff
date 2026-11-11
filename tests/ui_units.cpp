#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <cstdio>

#include "app/DocumentTab.h"
#include "app/LengthUnits.h"
#include "app/Theme.h"
#include "app/Widgets.h"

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

bool near(double a, double b, double tol = 1e-9) { return std::abs(a - b) <= tol * std::max(1.0, std::abs(b)); }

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

    LengthUnits& units = LengthUnits::instance();
    QDoubleSpinBox* spin = makeSpin(0.0, 1e6, 4, QStringLiteral("cm"));
    spin->show();
    spin->setValue(10.0);
    check(spin->text().contains("10.0000") && spin->suffix() == " cm", "a length spin box starts in centimetres");

    units.setUnit(LengthUnit::Millimetre);
    check(spin->suffix() == " mm" && spin->text().startsWith("100.0000"), "switching to millimetres re-labels the box and shows 100 mm");
    check(near(spin->value(), 10.0), "the stored value stays 10 cm");
    spin->findChild<QLineEdit*>()->setText(QStringLiteral("25 mm"));
    spin->interpretText();
    check(near(spin->value(), 2.5), "typing 25 mm stores 2.5 cm");

    units.setUnit(LengthUnit::Inch);
    check(spin->suffix() == " in" && spin->text().startsWith("0.9843"), "2.5 cm is shown as 0.9843 in");
    spin->findChild<QLineEdit*>()->setText(QStringLiteral("3 in"));
    spin->interpretText();
    check(near(spin->value(), 7.62), "typing 3 in stores 7.62 cm");

    units.setUnit(LengthUnit::Metre);
    spin->setValue(150.0);
    check(spin->suffix() == " m" && spin->text().startsWith("1.500000"), "150 cm is shown as 1.5 m");
    spin->findChild<QLineEdit*>()->setText(QStringLiteral("0.25"));
    spin->interpretText();
    check(near(spin->value(), 25.0), "typing 0.25 in metres stores 25 cm");

    spin->setRange(1.0, 100.0);
    spin->findChild<QLineEdit*>()->setText(QStringLiteral("5"));
    spin->interpretText();
    check(near(spin->value(), 100.0), "the range limit applies in centimetres (5 m clamps to 100 cm)");

    units.setUnit(LengthUnit::Centimetre);
    QDoubleSpinBox* angle = makeSpin(-360.0, 360.0, 3, QStringLiteral("°"));
    units.setUnit(LengthUnit::Inch);
    angle->setValue(45.0);
    check(angle->suffix() == " °" && near(angle->value(), 45.0), "an angle box is not affected by the length unit");
    units.setUnit(LengthUnit::Centimetre);

    Document doc{Project{}};
    doc.addPrimitive(PrimitiveKind::Cuboid, {0, 0, 0});
    DocumentTab tab(&doc);
    tab.resize(1280, 760);
    tab.show();
    wait(400);
    QComboBox* box = tab.findChild<QComboBox*>("lengthUnitBox");
    check(box != nullptr && box->count() == 5, "the build bar offers five length units");
    if (!box) return 1;
    tab.grab().save("/tmp/units_test_cm.png");

    box->setCurrentIndex(box->findData("mm"));
    emit box->activated(box->currentIndex());
    wait(300);
    check(doc.project().lengthUnit == LengthUnit::Millimetre, "choosing millimetres edits the project");
    check(units.unit() == LengthUnit::Millimetre, "the interface follows the project unit");
    doc.selectOnly(doc.project().bodies[0].id);
    wait(300);
    bool anyMm = false;
    for (QDoubleSpinBox* s : tab.findChildren<QDoubleSpinBox*>())
        if (s->suffix() == " mm") anyMm = true;
    check(anyMm, "property fields of the selected body are in millimetres");
    QComboBox* snap = nullptr;
    for (QComboBox* c : tab.findChildren<QComboBox*>())
        if (c->count() == 6 && c->itemText(0).endsWith("mm")) snap = c;
    check(snap != nullptr && std::abs(snap->itemData(2).toDouble() - 1.0) < 1e-12, "the snap list is in millimetres and its 10 mm entry stores 1 cm");
    tab.grab().save("/tmp/units_test_mm.png");

    doc.undoStack()->undo();
    wait(200);
    check(doc.project().lengthUnit == LengthUnit::Centimetre, "undo restores centimetres");
    check(units.unit() == LengthUnit::Centimetre, "the interface follows the undo");

    box->setCurrentIndex(box->findData("in"));
    emit box->activated(box->currentIndex());
    wait(300);
    tab.grab().save("/tmp/units_test_in.png");
    QString error;
    const QString path = "/tmp/units_test_roundtrip.kfs";
    check(doc.save(path, &error), "a project in inches saves");
    Document* loaded = nullptr;
    check(Document::load(path, &loaded, &error) && loaded && loaded->project().lengthUnit == LengthUnit::Inch, "the saved project reopens in inches");
    if (loaded && !doc.project().bodies.empty() && !loaded->project().bodies.empty())
        check(near(loaded->project().bodies[0].params[0], doc.project().bodies[0].params[0]), "the stored geometry in the saved file is unchanged");
    delete loaded;
    units.setUnit(LengthUnit::Centimetre);

    std::printf(failures == 0 ? "INTERFACE UI UNITS PASSED\n" : "INTERFACE UI UNITS FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
