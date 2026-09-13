#include "app/LengthUnits.h"

#include <QLineEdit>
#include <QLocale>
#include <QLabel>

#include "app/Document.h"

namespace keff {

LengthUnits& LengthUnits::instance() {
    static LengthUnits units;
    return units;
}

void LengthUnits::setUnit(LengthUnit unit) {
    if (unit == unit_) return;
    unit_ = unit;
    emit changed();
}

QString LengthUnits::format(double centimetres, int decimals) const {
    return QStringLiteral("%1 %2").arg(show(centimetres), 0, 'g', decimals + 2).arg(symbol());
}

LengthSpinBox::LengthSpinBox(QWidget* parent) : QDoubleSpinBox(parent) {
    setSuffix(QStringLiteral(" ") + LengthUnits::instance().symbol());
    connect(&LengthUnits::instance(), &LengthUnits::changed, this, &LengthSpinBox::refreshUnit);
}

void LengthSpinBox::refreshUnit() {
    setSuffix(QStringLiteral(" ") + LengthUnits::instance().symbol());
    lineEdit()->setText(textFromValue(value()) + suffix());
}

QString LengthSpinBox::textFromValue(double v) const {
    const LengthUnits& u = LengthUnits::instance();
    return QLocale().toString(u.show(v), 'f', decimals() + units::extraDecimals(u.unit()));
}

double LengthSpinBox::valueFromText(const QString& text) const {
    QString t = text;
    t.remove(suffix());
    t = t.trimmed();
    bool ok = false;
    double v = QLocale().toDouble(t, &ok);
    if (!ok) v = t.toDouble(&ok);
    if (!ok) return value();
    return LengthUnits::instance().read(v);
}

QValidator::State LengthSpinBox::validate(QString& input, int&) const {
    QString t = input;
    t.remove(suffix());
    t = t.trimmed();
    if (t.isEmpty() || t == QLatin1String("-") || t == QLatin1String("+") || t == QLatin1String(".") || t == QLatin1String(",")) return QValidator::Intermediate;
    bool ok = false;
    QLocale().toDouble(t, &ok);
    if (!ok) t.toDouble(&ok);
    return ok ? QValidator::Acceptable : QValidator::Intermediate;
}

QComboBox* installUnitControls(Document* doc, QHBoxLayout* layout, QComboBox* snap) {
    auto* label = new QLabel(QStringLiteral("Units"));
    label->setProperty("muted", true);
    label->setContentsMargins(6, 0, 2, 0);
    auto* box = new QComboBox;
    for (const QString& key : units::allKeys()) {
        const LengthUnit unit = units::fromKey(key);
        box->addItem(units::symbol(unit), key);
        box->setItemData(box->count() - 1, units::displayName(unit), Qt::ToolTipRole);
    }
    box->setMinimumWidth(58);
    box->setMaximumWidth(150);
    box->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    box->setMinimumContentsLength(2);
    box->setObjectName(QStringLiteral("lengthUnitBox"));
    box->setToolTip(QStringLiteral("Length unit used by all length fields, the grid and the results axes. Files always store centimeters."));
    const int at = layout->indexOf(snap);
    layout->insertWidget(at + 1, label);
    layout->insertWidget(at + 2, box);

    auto rebuildSnap = [snap] {
        const int index = std::max(0, snap->currentIndex());
        const LengthUnit unit = LengthUnits::instance().unit();
        const QVector<double> sizes = units::snapSizes(unit);
        const QSignalBlocker blocker(snap);
        snap->clear();
        for (double cm : sizes) snap->addItem(QStringLiteral("%1 %2").arg(units::fromCentimetres(cm, unit), 0, 'g', 4).arg(units::symbol(unit)), cm);
        snap->setCurrentIndex(std::min(index, snap->count() - 1));
    };
    auto syncBox = [box, doc] {
        const QSignalBlocker blocker(box);
        box->setCurrentIndex(box->findData(units::key(doc->project().lengthUnit)));
    };
    auto onUnitChanged = [box, snap, rebuildSnap, syncBox] {
        syncBox();
        rebuildSnap();
        emit snap->currentIndexChanged(snap->currentIndex());
    };
    auto applyProject = [doc, box, syncBox] {
        syncBox();
        if (box->isVisible()) LengthUnits::instance().setUnit(doc->project().lengthUnit);
    };
    QObject::connect(box, &QComboBox::activated, doc, [doc, box](int index) {
        const LengthUnit unit = units::fromKey(box->itemData(index).toString());
        doc->edit(QStringLiteral("Change units"), [unit](Project& p) { p.lengthUnit = unit; });
    });
    QObject::connect(doc, &Document::projectChanged, box, applyProject);
    QObject::connect(&LengthUnits::instance(), &LengthUnits::changed, box, onUnitChanged);
    syncBox();
    return box;
}

}
