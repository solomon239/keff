#pragma once

#include <QDialog>

#include "model/Tutorial.h"

namespace keff {

class TutorialChooser : public QDialog {
    Q_OBJECT
public:
    explicit TutorialChooser(const QList<Tutorial>& tutorials, QWidget* parent = nullptr);
    QString chosen() const { return chosen_; }

private:
    QString chosen_;
};

}
