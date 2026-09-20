#pragma once

#include <QFutureWatcher>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <atomic>
#include <memory>

#include "app/Document.h"
#include "app/PlotWidget.h"
#include "app/SimulationRunner.h"
#include "model/Validator.h"

namespace keff {

class RunPage : public QWidget {
    Q_OBJECT
public:
    explicit RunPage(Document* doc, QWidget* parent = nullptr);
    bool isChecking() const { return checking_; }
    bool isRunning() const { return runner_->isRunning(); }
    const CheckResult& lastResult() const { return result_; }

public slots:
    void runCheck();
    void cancelCheck();
    void startRun();
    void stopRun();

signals:
    void bodyActivated(int id);
    void progressChanged(int percent, const QString& stage);
    void checkFinished(bool passed, int errors, int warnings);
    void checkingChanged(bool checking);
    void settingsRequested();
    void runningChanged(bool running);
    void resultsReady();

private:
    void showResult(const CheckResult& result);
    void updateRunAvailability();

    Document* doc_;
    QPushButton* checkButton_;
    QPushButton* cancelButton_;
    QPushButton* runButton_;
    QPushButton* stopButton_;
    QProgressBar* progress_;
    QLabel* stage_;
    QLabel* summary_;
    QListWidget* list_;
    QLabel* device_;
    QLabel* runStatus_;
    QLabel* runNote_;
    QProgressBar* runProgress_;
    PlotWidget* livePlot_;
    SimulationRunner* runner_;
    QVector<PlotSeries> liveSeries_;
    bool runAfterCheck_ = false;
    QFutureWatcher<CheckResult> watcher_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    CheckResult result_;
    bool checking_ = false;
};

}
