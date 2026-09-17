#include "app/SimulationRunner.h"

#include <QPointer>
#include <QtConcurrent>

#include "app/RunLog.h"
#include "data/NuclearLibrary.h"
#include "transport/TransportModel.h"

namespace keff {

SimulationRunner::SimulationRunner(Document* doc, QObject* parent) : QObject(parent), doc_(doc) {
    qRegisterMetaType<keff::transport::BatchRecord>();
    qRegisterMetaType<std::shared_ptr<keff::transport::SimulationResults>>();
    connect(&watcher_, &QFutureWatcher<std::shared_ptr<transport::SimulationResults>>::finished, this, [this] {
        running_ = false;
        emit runningChanged(false);
        if (watcher_.result()) runlog::write(doc_->project(), *watcher_.result(), NuclearLibrary::instance().status().path);
        emit finished(watcher_.result());
    });
}

namespace {

bool anyMotion(const Body& b) {
    if (!b.motions.isEmpty()) return true;
    for (const Body& c : b.children)
        if (anyMotion(c)) return true;
    return false;
}

}

QString SimulationRunner::unsupportedReason(const Project& project) {
    if (project.hasMotion() && project.mode == SimMode::SteadyState) return QStringLiteral("Moving parts require a Transient or Eigenvalue project.");
    if (project.hasMotion()) {
        for (const Body& b : project.bodies)
            for (const Body& child : b.children)
                if (anyMotion(child)) return QStringLiteral("A motion must be assigned to the group itself; motions on bodies inside a group are not evaluated.");
    }
    if (project.mode != SimMode::Transient && project.hasTimedSource()) return QStringLiteral("Timed sources require a Transient project. An Eigenvalue run has no external source; use moving parts to vary the system, or a Transient run for a pulsed source.");
    return {};
}

void SimulationRunner::start() {
    if (running_) return;
    running_ = true;
    cancel_ = std::make_shared<std::atomic<bool>>(false);
    emit runningChanged(true);
    const Project project = doc_->project();
    auto cancel = cancel_;
    QPointer<SimulationRunner> self(this);
    watcher_.setFuture(QtConcurrent::run([project, cancel, self]() {
        auto results = std::make_shared<transport::SimulationResults>();
        results->mode = project.mode;
        results->title = project.title;
        QString error;
        QStringList warnings;
        auto post = [self](const std::function<void(SimulationRunner*)>& fn) {
            if (!self) return;
            QMetaObject::invokeMethod(self.data(), [self, fn] { if (self) fn(self.data()); }, Qt::QueuedConnection);
        };
        auto model = transport::TransportModel::build(
            project, transport::TransportOptions{}, &error, &warnings,
            [&](int percent, const QString& text) { post([percent, text](SimulationRunner* r) { emit r->stage(percent, text); }); });
        if (!model) {
            results->error = error;
            return results;
        }
        transport::RunCallbacks callbacks;
        callbacks.cancelled = [cancel] { return cancel->load(); };
        callbacks.onBatch = [&](int batch, int total, const transport::BatchRecord& record, double elapsed) {
            post([batch, total, record, elapsed](SimulationRunner* r) { emit r->batchFinished(batch, total, record, elapsed); });
        };
        post([](SimulationRunner* r) { emit r->stage(100, QStringLiteral("Running")); });
        *results = transport::runSimulation(project, *model, callbacks);
        results->warnings = warnings + results->warnings;
        return results;
    }));
}

void SimulationRunner::stop() {
    if (cancel_) cancel_->store(true);
}

}
