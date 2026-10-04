#pragma once

#include <QCheckBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <QWidget>
#include <vector>

#include "app/ReactorContent.h"
#include "app/ReactorView.h"
#include "app/Widgets.h"
#include "model/ReactorKinetics.h"

namespace keff {

class PowerGauge;
class TrendPlot;

class ReactorPage : public QWidget {
    Q_OBJECT
public:
    explicit ReactorPage(QWidget* parent = nullptr);

    void startTour();
    void endTour();
    bool tourActive() const { return tourIndex_ >= 0; }
    int tourIndex() const { return tourIndex_; }
    void goToStep(int index);
    ReactorView* view() const { return view_; }
    ReactorKinetics& kinetics() { return kinetics_; }
    void selectPart(ReactorPart part);
    void advance(double seconds);

signals:
    void backRequested();

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    void buildHeader(QVBoxLayout* root);
    QWidget* buildControls();
    QWidget* buildSidebar();
    void tick();
    void refreshReadouts();
    void setRodControlsEnabled(bool enabled);
    void applySliderTarget(int withdrawnPercent);
    void updateTourCondition();
    void showStep(int index);
    void setSliderSilently(int value);

    ReactorKinetics kinetics_;
    ReactorView* view_;
    PowerGauge* gauge_;
    TrendPlot* trend_;
    QSlider* rodSlider_;
    QLabel* rodValue_;
    QLabel* rodActual_;
    QPushButton* scramButton_;
    QPushButton* resetButton_;
    QWidget* rodBox_;
    QLabel* statusLabel_;
    QLabel* thermalValue_;
    QLabel* keffValue_;
    QLabel* rhoValue_;
    QLabel* periodValue_;
    QLabel* tempValue_;
    QPushButton* tourButton_;

    QFrame* tourCard_;
    QLabel* tourStep_;
    QLabel* tourTitle_;
    QLabel* tourBody_;
    QLabel* tourTask_;
    QProgressBar* tourProgress_;
    QPushButton* tourBack_;
    QPushButton* tourNext_;
    QPushButton* tourSkip_;
    QWidget* listHost_;
    std::vector<Section*> sections_;

    QTimer timer_;
    QElapsedTimer clock_;
    QElapsedTimer readoutClock_;
    QElapsedTimer trendClock_;
    int tourIndex_ = -1;
    bool taskDone_ = false;
    bool updatingSlider_ = false;
};

}
