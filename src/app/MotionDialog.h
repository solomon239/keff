#pragma once

#include <QComboBox>
#include <QDialog>
#include <QRadioButton>

#include "app/Widgets.h"
#include "model/Project.h"

namespace keff {

class MotionDialog : public QDialog {
    Q_OBJECT
public:
    MotionDialog(const Vec3& currentBase, const Vec3& pivotGuess, double tStart, double tEnd, QWidget* parent = nullptr);
    Motion motion() const;

private:
    void updateVisibility();

    Vec3 base_;
    QComboBox* kind_;
    QRadioButton* byDelta_;
    QRadioButton* toPoint_;
    QDoubleSpinBox* move_[3];
    QDoubleSpinBox* axis_[3];
    QDoubleSpinBox* pivot_[3];
    QDoubleSpinBox* angle_;
    QDoubleSpinBox* start_;
    QDoubleSpinBox* end_;
    QWidget* moveBox_;
    QWidget* rotateBox_;
};

}
