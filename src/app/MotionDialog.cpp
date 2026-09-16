#include "app/MotionDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>

namespace keff {

namespace {

QWidget* triple(QDoubleSpinBox* (&boxes)[3], double lo, double hi, const QString& suffix) {
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    const char* names[3] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i) {
        boxes[i] = makeSpin(lo, hi, 4, suffix);
        l->addWidget(new QLabel(QString::fromLatin1(names[i])));
        l->addWidget(boxes[i], 1);
    }
    return w;
}

}

MotionDialog::MotionDialog(const Vec3& currentBase, const Vec3& pivotGuess, double tStart, double tEnd, QWidget* parent)
    : QDialog(parent), base_(currentBase) {
    setWindowTitle(QStringLiteral("Add Motion"));
    setMinimumWidth(440);
    auto* root = new QVBoxLayout(this);
    root->addWidget(mutedLabel(QStringLiteral("Describe how this body moves while the simulation runs. It starts moving at the start time and arrives at the end time, moving at a steady speed in between.")));
    auto* form = new QFormLayout;
    kind_ = new QComboBox;
    kind_->addItems({QStringLiteral("Move in a straight line"), QStringLiteral("Rotate around an axis")});
    form->addRow(QStringLiteral("Type"), kind_);
    root->addLayout(form);

    moveBox_ = new QWidget;
    auto* ml = new QVBoxLayout(moveBox_);
    ml->setContentsMargins(0, 0, 0, 0);
    byDelta_ = new QRadioButton(QStringLiteral("Move by"));
    toPoint_ = new QRadioButton(QStringLiteral("Move to position (base of the body)"));
    byDelta_->setChecked(true);
    ml->addWidget(byDelta_);
    ml->addWidget(triple(move_, -1e6, 1e6, QStringLiteral("cm")));
    ml->addWidget(toPoint_);
    move_[2]->setValue(10.0);
    root->addWidget(moveBox_);

    rotateBox_ = new QWidget;
    auto* rl = new QFormLayout(rotateBox_);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->addRow(QStringLiteral("Axis direction"), triple(axis_, -1e6, 1e6, QString()));
    rl->addRow(QStringLiteral("Passes through"), triple(pivot_, -1e6, 1e6, QStringLiteral("cm")));
    angle_ = makeSpin(-1e6, 1e6, 3, QStringLiteral("°"));
    angle_->setValue(90.0);
    rl->addRow(QStringLiteral("Total angle"), angle_);
    axis_[0]->setValue(0);
    axis_[1]->setValue(0);
    axis_[2]->setValue(1);
    pivot_[0]->setValue(pivotGuess.x);
    pivot_[1]->setValue(pivotGuess.y);
    pivot_[2]->setValue(pivotGuess.z);
    root->addWidget(rotateBox_);

    auto* timeForm = new QFormLayout;
    start_ = makeSpin(-1e9, 1e9, 6, QStringLiteral("s"));
    end_ = makeSpin(-1e9, 1e9, 6, QStringLiteral("s"));
    start_->setValue(tStart);
    end_->setValue(tEnd);
    timeForm->addRow(QStringLiteral("Starts at"), start_);
    timeForm->addRow(QStringLiteral("Arrives at"), end_);
    root->addLayout(timeForm);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* ok = buttons->addButton(QStringLiteral("Add Motion"), QDialogButtonBox::AcceptRole);
    ok->setProperty("primary", true);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(kind_, &QComboBox::currentIndexChanged, this, &MotionDialog::updateVisibility);
    connect(toPoint_, &QRadioButton::toggled, this, [this](bool on) {
        if (!on) return;
        for (int i = 0; i < 3; ++i) move_[i]->setValue(base_[i]);
    });
    connect(byDelta_, &QRadioButton::toggled, this, [this](bool on) {
        if (!on) return;
        for (int i = 0; i < 3; ++i) move_[i]->setValue(i == 2 ? 10.0 : 0.0);
    });
    updateVisibility();
}

void MotionDialog::updateVisibility() {
    const bool move = kind_->currentIndex() == 0;
    moveBox_->setVisible(move);
    rotateBox_->setVisible(!move);
}

Motion MotionDialog::motion() const {
    Motion m;
    m.startTime = start_->value();
    m.endTime = end_->value();
    if (kind_->currentIndex() == 0) {
        m.kind = MotionKind::Translate;
        const Vec3 entered{move_[0]->value(), move_[1]->value(), move_[2]->value()};
        m.delta = toPoint_->isChecked() ? entered - base_ : entered;
    } else {
        m.kind = MotionKind::Rotate;
        m.axis = {axis_[0]->value(), axis_[1]->value(), axis_[2]->value()};
        m.pivot = {pivot_[0]->value(), pivot_[1]->value(), pivot_[2]->value()};
        m.angle = angle_->value();
    }
    return m;
}

}
