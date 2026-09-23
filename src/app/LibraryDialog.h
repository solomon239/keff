#pragma once

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QTableWidget>

#include "data/LibraryScan.h"

namespace keff {

class LibraryDialog : public QDialog {
    Q_OBJECT
public:
    explicit LibraryDialog(const QString& location, QWidget* parent = nullptr);
    const LibraryReport& report() const { return report_; }
    int visibleRows() const;
    void setFilter(int index) { filter_->setCurrentIndex(index); }
    void setSearch(const QString& text) { search_->setText(text); }
    QTableWidget* table() const { return table_; }
    QString detailText() const { return detail_->text(); }

private:
    void fill();
    void showDetail();

    LibraryReport report_;
    QLabel* verdict_;
    QComboBox* filter_;
    QLineEdit* search_;
    QTableWidget* table_;
    QLabel* detail_;
    QVector<const LibraryEntry*> rows_;
};

}
