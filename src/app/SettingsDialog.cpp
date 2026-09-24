#include "app/SettingsDialog.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSettings>

#include "app/ComputeInfo.h"
#include "app/LibraryDialog.h"
#include "data/LibraryScan.h"
#include "app/Theme.h"
#include "app/Widgets.h"
#include "data/NuclearLibrary.h"

namespace keff {

SettingsDialog::SettingsDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Settings"));
    setMinimumWidth(620);
    auto* root = new QVBoxLayout(this);
    root->setSpacing(14);

    auto* data = new QGroupBox(QStringLiteral("Nuclear Data"));
    auto* dl = new QVBoxLayout(data);
    dl->addWidget(mutedLabel(QStringLiteral("KEFF reads cross sections and scattering data from an OpenMC-format library (ENDF/B, JEFF or JENDL converted to HDF5). Select the folder that contains cross_sections.xml.")));
    auto* row = new QHBoxLayout;
    path_ = new QLineEdit(QSettings().value(QStringLiteral("data/path")).toString());
    auto* browse = new QPushButton(QStringLiteral("Browse…"));
    row->addWidget(path_, 1);
    row->addWidget(browse);
    dl->addLayout(row);
    status_ = new QLabel;
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::RichText);
    dl->addWidget(status_);
    counts_ = mutedLabel({});
    dl->addWidget(counts_);
    verdict_ = new QLabel;
    verdict_->setObjectName(QStringLiteral("libraryVerdictSummary"));
    verdict_->setWordWrap(true);
    verdict_->setTextFormat(Qt::PlainText);
    dl->addWidget(verdict_);
    auto* inspectButton = new QPushButton(QStringLiteral("Inspect Library…"));
    inspectButton->setObjectName(QStringLiteral("inspectLibrary"));
    inspectButton->setToolTip(QStringLiteral("List every nuclide, thermal table and photon element in the index with its file status."));
    dl->addWidget(inspectButton, 0, Qt::AlignLeft);
    connect(inspectButton, &QPushButton::clicked, this, &SettingsDialog::inspect);
    root->addWidget(data);

    auto* compute = new QGroupBox(QStringLiteral("Compute Device"));
    auto* cl = new QFormLayout(compute);
    const ComputeInfo info = ComputeInfo::detect();
    cl->addRow(QStringLiteral("Simulation device"), new QLabel(QStringLiteral("<b>%1</b>").arg(info.deviceName)));
    cl->addRow(QStringLiteral("Processor"), new QLabel(info.processor));
    cl->addRow(QStringLiteral("Threads used"), new QLabel(QString::number(info.threads)));
    cl->addRow(QStringLiteral("Graphics card"), mutedLabel(info.gpuNote));
    root->addWidget(compute);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* applyButton = buttons->addButton(QStringLiteral("Load Library"), QDialogButtonBox::ActionRole);
    applyButton->setProperty("primary", true);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    connect(browse, &QPushButton::clicked, this, &SettingsDialog::browse);
    connect(applyButton, &QPushButton::clicked, this, &SettingsDialog::apply);
    refreshStatus();
}

void SettingsDialog::browse() {
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Select the nuclear data folder"), path_->text());
    if (dir.isEmpty()) return;
    path_->setText(dir);
    apply();
}

void SettingsDialog::apply() {
    NuclearLibrary& lib = NuclearLibrary::instance();
    if (lib.load(path_->text().trimmed())) QSettings().setValue(QStringLiteral("data/path"), path_->text().trimmed());
    refreshStatus();
}

void SettingsDialog::inspect() {
    const QString location = NuclearLibrary::instance().status().loaded ? NuclearLibrary::instance().status().path : path_->text().trimmed();
    LibraryDialog dialog(location, this);
    dialog.exec();
}

void SettingsDialog::refreshStatus() {
    const QString where = NuclearLibrary::instance().status().loaded ? NuclearLibrary::instance().status().path : path_->text().trimmed();
    if (where.isEmpty()) {
        verdict_->clear();
    } else {
        const LibraryReport report = librarycheck::scan(where);
        verdict_->setText(report.verdict());
        verdict_->setStyleSheet(QStringLiteral("color: %1;").arg((report.indexValid && report.broken() == 0 ? theme::palette().success : theme::palette().warning).name()));
    }
    const LibraryStatus& s = NuclearLibrary::instance().status();
    const auto& pal = theme::palette();
    if (s.loaded) {
        status_->setText(QStringLiteral("<span style='color:%1'>●</span> %2<br><span style='color:%3'>%4</span>")
                             .arg(pal.success.name(), s.message, pal.textMuted.name(), s.path.toHtmlEscaped()));
        counts_->setText(QStringLiteral("%1 neutron nuclides · %2 thermal scattering tables · %3 photon elements")
                             .arg(s.neutronNuclides).arg(s.thermalTables).arg(s.photonElements));
    } else {
        status_->setText(QStringLiteral("<span style='color:%1'>●</span> %2").arg(pal.warning.name(), s.message));
        counts_->clear();
    }
}

}
