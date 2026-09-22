#pragma once

#include "app/KTimePlot.h"
#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QWidget>

#include <QTimer>

#include "app/CutawayView.h"
#include "app/Document.h"
#include "transport/Field.h"
#include "app/PlotWidget.h"

namespace keff {

class ResultsPage : public QWidget {
    Q_OBJECT
public:
    explicit ResultsPage(Document* doc, QWidget* parent = nullptr);

signals:
    void openRequested();
    void saveRequested();

private:
    void refresh();
    void updateSlice();
    void updateCutaway();
    void updateTimeBar();
    void showTime(int index);
    void fillOverview(const transport::SimulationResults& r);
    void rebuildSelectors();
    void syncResultName(const QString& name, int source);
    void particleToggled(int view);
    void groupChanged(int view, int index);
    transport::FieldRequest currentRequest() const;
    void updateOutlines();
    double timeOfIndex(const transport::Field& field) const;
    QString readoutText(const transport::Field& field, int ix, int iy, int iz, double factor) const;
    void refreshSliceReadout();
    void refreshCutReadout();

    Document* doc_;
    QStackedWidget* stack_;
    QWidget* summaryHost_;
    QHBoxLayout* summaryLayout_;
    QLabel* warnings_;
    QPushButton* overviewButton_;
    QPushButton* mapsButton_;
    QStackedWidget* views_;
    PlotWidget* kPlot_;
    KTimePlot* kTimePlot_ = nullptr;
    PlotWidget* entropyPlot_;
    PlotWidget* timePlot_;
    QWidget* timeBar_;
    QPushButton* playButton_;
    QSlider* timeSlider_;
    QLabel* timeLabel_;
    QTimer* playTimer_;
    int timeIndex_ = 0;
    int timeCount_ = 1;
    double timeLo_ = 0.0;
    double timeHi_ = 0.0;
    QLabel* estimateTable_;
    QComboBox* tally_;
    QComboBox* plane_;
    QSlider* position_;
    QLabel* positionLabel_;
    QCheckBox* log_;
    QCheckBox* error_;
    QCheckBox* scale_;
    QLabel* units_;
    SliceView* slice_;
    QPushButton* cutButton_;
    CutawayView* cutaway_;
    QComboBox* cutTally_;
    QComboBox* cutAxis_;
    QComboBox* cutView_;
    QSlider* cutOffset_;
    QLabel* cutOffsetLabel_;
    QCheckBox* cutFlip_;
    QCheckBox* cutLog_;
    QCheckBox* cutError_;
    QCheckBox* cutScale_;
    QPushButton* cutAlign_;
    QLabel* cutUnits_;
    QWidget* particleHost_[2] = {nullptr, nullptr};
    QHBoxLayout* particleLayout_[2] = {nullptr, nullptr};
    QVector<QCheckBox*> particleBoxes_[2];
    QComboBox* group_[2] = {nullptr, nullptr};
    QStringList selectedParticles_;
    bool updating_ = false;
    bool centerSlice_ = true;
    QCheckBox* outlineBox_ = nullptr;
    QCheckBox* cutOutlineBox_ = nullptr;
    QCheckBox* timeLog_ = nullptr;
    QLabel* sliceReadout_ = nullptr;
    QLabel* cutReadout_ = nullptr;
    transport::Field sliceField_;
    transport::Field cutField_;
    double sliceFactor_ = 1.0;
    double cutFactor_ = 1.0;
    int sliceAxis_ = 2;
    int sliceIndex_ = 0;
    int pinnedColumn_ = -1;
    int pinnedRow_ = -1;
    VoxelPick cutPick_;
    std::vector<outline::Segment> cutEdges_;
    double cutEdgesTime_ = -1.0e300;
    bool edgesDirty_ = true;
};

}
