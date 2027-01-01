#include "app/ImportDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QSettings>
#include <QVBoxLayout>

namespace keff {

bool askImportOptions(QWidget* parent, const QString& path, geometry_import::Options* options) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool unit = geometry_import::needsUnit(suffix);
    const bool axis = geometry_import::offersUpAxis(suffix);
    const bool quality = geometry_import::isCad(suffix);
    if (!unit && !axis && !quality) return true;

    QSettings settings;
    QDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("Import Geometry"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* title = new QLabel(QFileInfo(path).fileName());
    title->setTextFormat(Qt::PlainText);
    layout->addWidget(title);
    auto* form = new QFormLayout;
    layout->addLayout(form);

    QComboBox* units = nullptr;
    if (unit) {
        units = new QComboBox;
        units->addItem(QStringLiteral("Millimetres"), 0.1);
        units->addItem(QStringLiteral("Centimetres"), 1.0);
        units->addItem(QStringLiteral("Metres"), 100.0);
        units->addItem(QStringLiteral("Inches"), 2.54);
        units->setCurrentIndex(std::clamp(settings.value(QStringLiteral("import/unit"), 0).toInt(), 0, 3));
        form->addRow(QStringLiteral("Units of the file"), units);
    }
    QCheckBox* yUp = nullptr;
    if (axis) {
        yUp = new QCheckBox(QStringLiteral("The Y axis points up in this file"));
        yUp->setChecked(settings.value(QStringLiteral("import/y_up/") + suffix, false).toBool());
        form->addRow(QString(), yUp);
    }
    QComboBox* detail = nullptr;
    if (quality) {
        detail = new QComboBox;
        detail->addItems({QStringLiteral("Standard"), QStringLiteral("Fine"), QStringLiteral("Very fine")});
        detail->setCurrentIndex(std::clamp(settings.value(QStringLiteral("import/quality"), 1).toInt(), 0, 2));
        detail->setToolTip(QStringLiteral("Curved faces are converted to flat triangles. Finer settings keep volumes and masses closer to the CAD model and run more slowly."));
        form->addRow(QStringLiteral("Curved surface detail"), detail);
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) return false;

    if (units) {
        options->centimetresPerUnit = units->currentData().toDouble();
        settings.setValue(QStringLiteral("import/unit"), units->currentIndex());
    }
    if (yUp) {
        options->yUp = yUp->isChecked();
        settings.setValue(QStringLiteral("import/y_up/") + suffix, options->yUp);
    }
    if (detail) {
        options->quality = detail->currentIndex();
        settings.setValue(QStringLiteral("import/quality"), options->quality);
    }
    return true;
}

}
