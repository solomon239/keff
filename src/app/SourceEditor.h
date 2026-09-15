#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>

#include "app/Widgets.h"
#include "model/Capabilities.h"
#include "model/Project.h"

namespace keff {

class SourceEditor : public QWidget {
    Q_OBJECT
public:
    explicit SourceEditor(QWidget* parent = nullptr);

    void setSource(const SourceDef& source, BodyKind kind, const Capabilities& caps);
    const SourceDef& source() const { return source_; }
    QList<Section*> sections() const { return {particleSection_, directionSection_, energySection_, timeSection_}; }

signals:
    void sourceChanged(const SourceDef& source);

private:
    void load();
    void changed();
    void updateVisibility();
    void updateSummaries();

    SourceDef source_;
    BodyKind kind_ = BodyKind::Primitive;
    Capabilities caps_;
    bool updating_ = false;

    Section* particleSection_;
    Section* directionSection_;
    Section* energySection_;
    Section* timeSection_;
    FormGrid* particleGrid_;
    FormGrid* directionGrid_;
    FormGrid* energyGrid_;
    FormGrid* timeGrid_;

    QComboBox* particle_;
    QWidget* ionRow_;
    QSpinBox* ionZ_;
    QSpinBox* ionA_;
    SciEdit* intensity_;
    QComboBox* angle_;
    QWidget* directionRow_;
    QDoubleSpinBox* dirX_;
    QDoubleSpinBox* dirY_;
    QDoubleSpinBox* dirZ_;
    QDoubleSpinBox* coneAngle_;
    QDoubleSpinBox* beamRadius_;
    QComboBox* spectrum_;
    QStackedWidget* spectrumPages_;
    QDoubleSpinBox* energy_;
    QTableWidget* lines_;
    QDoubleSpinBox* wattA_;
    QDoubleSpinBox* wattB_;
    QDoubleSpinBox* temperature_;
    QComboBox* fissionNuclide_;
    QLineEdit* emissionNuclide_;
    QCheckBox* timed_;
    QDoubleSpinBox* start_;
    QDoubleSpinBox* stop_;
    QWidget* timeRow_;
    QLabel* timeHint_;
};

}
