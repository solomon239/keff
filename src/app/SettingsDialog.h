#pragma once

#include <QDialog>
#include <QLabel>
#include <QLineEdit>

namespace keff {

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);

private:
    void refreshStatus();
    void browse();
    void apply();
    void inspect();

    QLineEdit* path_;
    QLabel* status_;
    QLabel* counts_;
    QLabel* verdict_;
};

}
