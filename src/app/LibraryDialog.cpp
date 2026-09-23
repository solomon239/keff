#include "app/LibraryDialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>

#include "app/Theme.h"
#include "app/Widgets.h"

namespace keff {

namespace {

QString sizeText(qint64 bytes) {
    if (bytes >= (1 << 20)) return QStringLiteral("%1 MB").arg(bytes / 1048576.0, 0, 'f', 1);
    if (bytes >= 1024) return QStringLiteral("%1 kB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 B").arg(bytes);
}

}

LibraryDialog::LibraryDialog(const QString& location, QWidget* parent) : QDialog(parent), report_(librarycheck::scan(location)) {
    setWindowTitle(QStringLiteral("Nuclear Data Library"));
    setMinimumSize(760, 520);
    auto* root = new QVBoxLayout(this);
    const auto& pal = theme::palette();
    verdict_ = new QLabel(report_.verdict());
    verdict_->setObjectName(QStringLiteral("libraryVerdict"));
    verdict_->setWordWrap(true);
    verdict_->setTextFormat(Qt::PlainText);
    const bool good = report_.indexValid && report_.broken() == 0 && !report_.entries.isEmpty();
    verdict_->setStyleSheet(QStringLiteral("color: %1;").arg((good ? pal.success : pal.warning).name()));
    root->addWidget(verdict_);

    auto* bar = new QHBoxLayout;
    filter_ = new QComboBox;
    filter_->addItems({QStringLiteral("Neutron nuclides"), QStringLiteral("Thermal scattering tables"), QStringLiteral("Photon elements"), QStringLiteral("Problems only")});
    search_ = new QLineEdit;
    search_->setPlaceholderText(QStringLiteral("Search by name"));
    search_->setClearButtonEnabled(true);
    bar->addWidget(filter_);
    bar->addWidget(search_, 1);
    root->addLayout(bar);

    table_ = new QTableWidget(0, 4);
    table_->setHorizontalHeaderLabels({QStringLiteral("Name"), QStringLiteral("File"), QStringLiteral("Size"), QStringLiteral("Status")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->verticalHeader()->setVisible(false);
    root->addWidget(table_, 1);

    detail_ = mutedLabel(QStringLiteral("Select a row to display its temperatures and details."));
    detail_->setObjectName(QStringLiteral("libraryDetail"));
    detail_->setTextFormat(Qt::PlainText);
    root->addWidget(detail_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    connect(filter_, &QComboBox::currentIndexChanged, this, [this](int) { fill(); });
    connect(search_, &QLineEdit::textChanged, this, [this](const QString&) { fill(); });
    connect(table_, &QTableWidget::itemSelectionChanged, this, &LibraryDialog::showDetail);
    connect(table_, &QTableWidget::currentCellChanged, this, [this](int, int, int, int) { showDetail(); });
    fill();
}

int LibraryDialog::visibleRows() const { return table_->rowCount(); }

void LibraryDialog::fill() {
    static const char* types[] = {"neutron", "thermal", "photon"};
    const int mode = filter_->currentIndex();
    const QString needle = search_->text().trimmed();
    rows_.clear();
    for (const LibraryEntry& e : report_.entries) {
        if (mode < 3 && e.type != QLatin1String(types[mode])) continue;
        if (mode == 3 && e.state == FileState::Ok) continue;
        if (!needle.isEmpty() && !e.names.join(' ').contains(needle, Qt::CaseInsensitive)) continue;
        rows_.append(&e);
    }
    std::sort(rows_.begin(), rows_.end(), [](const LibraryEntry* a, const LibraryEntry* b) { return a->names.value(0) < b->names.value(0); });
    table_->clearSelection();
    table_->setCurrentCell(-1, -1);
    table_->setRowCount(rows_.size());
    const auto& pal = theme::palette();
    for (int i = 0; i < rows_.size(); ++i) {
        const LibraryEntry& e = *rows_[i];
        table_->setItem(i, 0, new QTableWidgetItem(e.names.join(' ')));
        table_->setItem(i, 1, new QTableWidgetItem(e.relativePath));
        table_->setItem(i, 2, new QTableWidgetItem(e.state == FileState::Missing ? QString() : sizeText(e.bytes)));
        auto* state = new QTableWidgetItem(librarycheck::stateText(e.state));
        state->setForeground(e.state == FileState::Ok ? pal.success : pal.warning);
        table_->setItem(i, 3, state);
    }
    detail_->setText(QStringLiteral("Select a row to display its temperatures and details."));
}

void LibraryDialog::showDetail() {
    const QModelIndexList selected = table_->selectionModel()->selectedRows();
    const int row = selected.isEmpty() ? table_->currentRow() : selected.first().row();
    if (row < 0 || row >= rows_.size()) return;
    const LibraryEntry& e = *rows_[row];
    QString text = QStringLiteral("%1: %2").arg(e.names.join(' '), librarycheck::stateExplanation(e.state));
    if (e.state == FileState::Ok) {
        if (e.type == QLatin1String("neutron")) {
            const QStringList temps = librarycheck::temperatures(e.absolutePath, e.names.value(0));
            text += temps.isEmpty() ? QStringLiteral("\nTemperatures: could not be read from the file.") : QStringLiteral("\nTemperatures: %1").arg(temps.join(QStringLiteral(", ")));
        } else if (e.type == QLatin1String("thermal")) {
            const QStringList temps = librarycheck::temperatures(e.absolutePath, e.names.value(0));
            const QStringList nuclides = librarycheck::thermalNuclides(e.absolutePath);
            text += QStringLiteral("\nApplies to: %1").arg(nuclides.isEmpty() ? QStringLiteral("not listed") : nuclides.join(QStringLiteral(", ")));
            text += temps.isEmpty() ? QString() : QStringLiteral("\nTemperatures: %1").arg(temps.join(QStringLiteral(", ")));
        }
    }
    detail_->setText(text);
}

}
