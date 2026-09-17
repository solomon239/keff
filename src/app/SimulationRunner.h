#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <atomic>
#include <memory>

#include "app/Document.h"
#include "transport/Simulation.h"

namespace keff {

class SimulationRunner : public QObject {
    Q_OBJECT
public:
    explicit SimulationRunner(Document* doc, QObject* parent = nullptr);

    bool isRunning() const { return running_; }
    static QString unsupportedReason(const Project& project);

public slots:
    void start();
    void stop();

signals:
    void stage(int percent, const QString& text);
    void batchFinished(int batch, int total, const keff::transport::BatchRecord& record, double elapsedSeconds);
    void finished(std::shared_ptr<keff::transport::SimulationResults> results);
    void runningChanged(bool running);

private:
    Document* doc_;
    QFutureWatcher<std::shared_ptr<transport::SimulationResults>> watcher_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    bool running_ = false;
};

}

Q_DECLARE_METATYPE(keff::transport::BatchRecord)
Q_DECLARE_METATYPE(std::shared_ptr<keff::transport::SimulationResults>)
