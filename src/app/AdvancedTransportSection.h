#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QObject>
#include <QSpinBox>

#include "app/Document.h"
#include "app/Widgets.h"

namespace keff {

class AdvancedTransportSection : public QObject {
    Q_OBJECT
public:
    AdvancedTransportSection(Document* doc, QVBoxLayout* column, QWidget* parent);

private:
    void refresh();
    void change(const QString& text, const std::function<void(AdvancedSettings&)>& fn, int mergeKey);
    template <class Spin, class Fn>
    void bindSpin(Spin* spin, const QString& text, int key, Fn apply);

    Document* doc_;
    bool refreshing_ = false;
    Section* varianceSection_;
    Section* temperatureSection_;
    Section* physicsSection_;
    QCheckBox* survival_;
    QDoubleSpinBox* cutoff_;
    QDoubleSpinBox* survive_;
    QCheckBox* windows_;
    QCheckBox* ckptSurface_;
    QCheckBox* ckptCollision_;
    QSpinBox* meshX_;
    QSpinBox* meshY_;
    QSpinBox* meshZ_;
    QSpinBox* groups_;
    QDoubleSpinBox* upper_;
    QDoubleSpinBox* survivalRatio_;
    QSpinBox* maxSplit_;
    QSpinBox* interval_;
    QSpinBox* realizations_;
    QDoubleSpinBox* threshold_;
    QCheckBox* sourceBias_;
    QDoubleSpinBox* biasX_;
    QDoubleSpinBox* biasY_;
    QDoubleSpinBox* biasZ_;
    QDoubleSpinBox* biasAngle_;
    QDoubleSpinBox* biasFraction_;
    QDoubleSpinBox* temperature_;
    QComboBox* method_;
    QDoubleSpinBox* tolerance_;
    QCheckBox* dbrc_;
    QLineEdit* dbrcNuclides_;
    QDoubleSpinBox* dbrcMin_;
    QDoubleSpinBox* dbrcMax_;
    QCheckBox* photons_;
};

}
