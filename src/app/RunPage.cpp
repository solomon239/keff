#include "app/RunPage.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QLabel>
#include <QPointer>
#include <QtConcurrent>

#include "app/ComputeInfo.h"
#include "app/Icons.h"
#include "app/Theme.h"
#include "app/Widgets.h"

namespace keff {

RunPage::RunPage(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    auto* content = new QWidget;
    content->setMaximumWidth(1240);
    auto* root = new QHBoxLayout(content);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(18);
    auto* inner = new QWidget;
    inner->setObjectName(QStringLiteral("runPageInner"));
    auto* outer = new QHBoxLayout(inner);
    outer->setContentsMargins(28, 24, 28, 28);
    outer->addStretch(1);
    outer->addWidget(content, 100);
    outer->addStretch(1);
    auto* scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setWidget(inner);
    auto* page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->addWidget(scroll);

    auto* checkCard = new QFrame;
    checkCard->setProperty("card", true);
    auto* cl = new QVBoxLayout(checkCard);
    cl->setContentsMargins(18, 16, 18, 16);
    cl->setSpacing(10);
    auto* title = new QLabel(QStringLiteral("Model Check"));
    title->setProperty("subheading", true);
    cl->addWidget(title);
    cl->addWidget(mutedLabel(QStringLiteral("Verifies the model before execution: overlapping bodies, bodies without a material, unknown isotopes and unsupported option combinations.")));
    auto* row = new QHBoxLayout;
    checkButton_ = new QPushButton(QStringLiteral("Run Check"));
    checkButton_->setObjectName(QStringLiteral("runCheck"));
    checkButton_->setIcon(icons::icon(icons::Id::Check));
    checkButton_->setProperty("primary", true);
    cancelButton_ = new QPushButton(QStringLiteral("Cancel"));
    cancelButton_->setEnabled(false);
    row->addWidget(checkButton_);
    row->addWidget(cancelButton_);
    row->addStretch(1);
    cl->addLayout(row);
    progress_ = new QProgressBar;
    progress_->setRange(0, 100);
    progress_->setValue(0);
    cl->addWidget(progress_);
    stage_ = mutedLabel({});
    cl->addWidget(stage_);
    summary_ = new QLabel;
    summary_->setProperty("subheading", true);
    cl->addWidget(summary_);
    list_ = new QListWidget;
    list_->setIconSize(QSize(18, 18));
    list_->setWordWrap(true);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    cl->addWidget(list_, 1);
    cl->addWidget(mutedLabel(QStringLiteral("Double-click a message to select the referenced body.")));
    root->addWidget(checkCard, 3);

    auto* runCard = new QFrame;
    runCard->setProperty("card", true);
    auto* rl = new QVBoxLayout(runCard);
    rl->setContentsMargins(18, 16, 18, 16);
    rl->setSpacing(10);
    auto* rt = new QLabel(QStringLiteral("Simulation"));
    rt->setProperty("subheading", true);
    rl->addWidget(rt);
    const ComputeInfo info = ComputeInfo::detect();
    device_ = new QLabel(QStringLiteral("Compute device: <b>%1</b> · %2 threads<br><span style='color:#a3a3a3'>%3</span>").arg(info.deviceName).arg(info.threads).arg(info.processor.toHtmlEscaped()));
    device_->setTextFormat(Qt::RichText);
    device_->setWordWrap(true);
    rl->addWidget(device_);
    runButton_ = new QPushButton(QStringLiteral("Run Simulation"));
    runButton_->setObjectName(QStringLiteral("runSimulation"));
    runButton_->setIcon(icons::icon(icons::Id::Run));
    runButton_->setProperty("primary", true);
    stopButton_ = new QPushButton(QStringLiteral("Stop"));
    stopButton_->setIcon(icons::icon(icons::Id::Stop));
    stopButton_->setEnabled(false);
    auto* rb = new QHBoxLayout;
    rb->addWidget(runButton_, 1);
    rb->addWidget(stopButton_);
    rl->addLayout(rb);
    runProgress_ = new QProgressBar;
    runProgress_->setRange(0, 100);
    runProgress_->setValue(0);
    rl->addWidget(runProgress_);
    runStatus_ = new QLabel;
    runStatus_->setWordWrap(true);
    runStatus_->setTextFormat(Qt::RichText);
    rl->addWidget(runStatus_);
    livePlot_ = new PlotWidget;
    livePlot_->setTitle(QStringLiteral("k-effective per batch"));
    livePlot_->setAxisLabels(QStringLiteral("Batch"), QStringLiteral("k-effective"));
    livePlot_->setMinimumHeight(230);
    rl->addWidget(livePlot_, 1);
    runNote_ = mutedLabel({});
    rl->addWidget(runNote_);
    auto* settings = new QPushButton(QStringLiteral("Settings…"));
    settings->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    rl->addWidget(settings);
    root->addWidget(runCard, 2);

    connect(checkButton_, &QPushButton::clicked, this, &RunPage::runCheck);
    connect(cancelButton_, &QPushButton::clicked, this, &RunPage::cancelCheck);
    connect(settings, &QPushButton::clicked, this, &RunPage::settingsRequested);
    runner_ = new SimulationRunner(doc_, this);
    connect(runButton_, &QPushButton::clicked, this, &RunPage::startRun);
    connect(stopButton_, &QPushButton::clicked, this, &RunPage::stopRun);
    connect(doc_, &Document::projectChanged, this, &RunPage::updateRunAvailability);
    connect(runner_, &SimulationRunner::runningChanged, this, [this](bool running) {
        stopButton_->setEnabled(running);
        checkButton_->setEnabled(!running && !checking_);
        updateRunAvailability();
        emit runningChanged(running);
    });
    connect(runner_, &SimulationRunner::stage, this, [this](int percent, const QString& text) {
        runProgress_->setValue(percent == 100 ? 0 : percent);
        runStatus_->setText(text);
        emit progressChanged(percent == 100 ? 1 : percent, text);
    });
    connect(runner_, &SimulationRunner::batchFinished, this, [this](int batch, int total, const keff::transport::BatchRecord& r, double elapsed) {
        runProgress_->setValue(100 * batch / std::max(1, total));
        QString text = QStringLiteral("Batch %1 of %2").arg(batch).arg(total);
        if (doc_->project().mode == SimMode::Eigenvalue) {
            if (r.active) text += QStringLiteral(" · k-effective %1 ± %2").arg(r.kRunning, 0, 'f', 5).arg(r.kRunningStdev, 0, 'f', 5);
            else text += QStringLiteral(" · inactive batch (source convergence)");
            if (liveSeries_.isEmpty()) {
                PlotSeries running;
                running.name = QStringLiteral("cumulative mean");
                running.color = QColor(0x2f, 0x86, 0xd6);
                PlotSeries gen;
                gen.name = QStringLiteral("batch value");
                gen.color = QColor(0xa3, 0xa3, 0xa3);
                gen.dashed = true;
                liveSeries_ = {gen, running};
            }
            liveSeries_[0].points.append(QPointF(batch, r.kCollision));
            if (r.active) {
                liveSeries_[1].points.append(QPointF(batch, r.kRunning));
                liveSeries_[1].sigma.append(r.kRunningStdev);
            }
            livePlot_->setSeries(liveSeries_);
            livePlot_->setReferenceLine(1.0, QStringLiteral("critical"));
            livePlot_->setShadedUntil(doc_->project().settings.inactiveBatches);
        }
        text += QStringLiteral(" · %1\u00A0s").arg(elapsed, 0, 'f', 1);
        runStatus_->setText(text);
        emit progressChanged(batch * 100 / std::max(1, total), text);
    });
    connect(runner_, &SimulationRunner::finished, this, [this](std::shared_ptr<keff::transport::SimulationResults> r) {
        runProgress_->setValue(r->ok ? 100 : 0);
        if (!r->error.isEmpty()) {
            runStatus_->setText(QStringLiteral("<span style='color:%1'>%2</span>").arg(theme::palette().danger.name(), r->error.toHtmlEscaped()));
        } else if (r->cancelled) {
            runStatus_->setText(QStringLiteral("Run terminated by user."));
        } else {
            runStatus_->setText(QStringLiteral("Run completed in %1 s.").arg(r->seconds, 0, 'f', 1));
            doc_->setResults(r);
            emit resultsReady();
        }
        emit progressChanged(100, QString());
    });
    updateRunAvailability();
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const int id = item->data(Qt::UserRole).toInt();
        if (id) emit bodyActivated(id);
    });
    connect(&watcher_, &QFutureWatcher<CheckResult>::finished, this, [this] {
        checking_ = false;
        const CheckResult r = watcher_.result();
        checkButton_->setEnabled(!runner_->isRunning());
        cancelButton_->setEnabled(false);
        emit checkingChanged(false);
        updateRunAvailability();
        if (r.cancelled) {
            stage_->setText(QStringLiteral("Check cancelled."));
            progress_->setValue(0);
            emit progressChanged(0, QString());
            return;
        }
        result_ = r;
        showResult(r);
        if (runAfterCheck_) {
            runAfterCheck_ = false;
            if (r.passed()) runner_->start();
            else runStatus_->setText(QStringLiteral("The model contains errors. Resolve them and run again."));
        }
        emit progressChanged(100, QStringLiteral("Check complete"));
        emit checkFinished(r.passed(), r.count(CheckIssue::Severity::Error), r.count(CheckIssue::Severity::Warning));
    });
}

void RunPage::runCheck() {
    if (checking_) return;
    checking_ = true;
    checkButton_->setEnabled(false);
    cancelButton_->setEnabled(true);
    runButton_->setEnabled(false);
    list_->clear();
    summary_->clear();
    progress_->setValue(0);
    emit checkingChanged(true);
    cancel_ = std::make_shared<std::atomic<bool>>(false);
    const Project project = doc_->project();
    auto cancel = cancel_;
    QPointer<RunPage> self(this);
    watcher_.setFuture(QtConcurrent::run([project, cancel, self]() {
        return keff::runCheck(project,
                        [self](int percent, const QString& stage) {
                            if (!self) return;
                            QMetaObject::invokeMethod(self.data(), [self, percent, stage] {
                                if (!self) return;
                                self->progress_->setValue(percent);
                                self->stage_->setText(stage);
                                emit self->progressChanged(percent, stage);
                            }, Qt::QueuedConnection);
                        },
                        cancel.get());
    }));
}

void RunPage::startRun() {
    if (checking_ || runner_->isRunning()) return;
    liveSeries_.clear();
    livePlot_->setSeries({});
    runProgress_->setValue(0);
    runStatus_->setText(QStringLiteral("Verifying model…"));
    runAfterCheck_ = true;
    runCheck();
}

void RunPage::stopRun() { runner_->stop(); }

void RunPage::updateRunAvailability() {
    const QString reason = SimulationRunner::unsupportedReason(doc_->project());
    const bool ok = reason.isEmpty() && !checking_ && !runner_->isRunning();
    runButton_->setEnabled(ok);
    runButton_->setToolTip(reason.isEmpty() ? QStringLiteral("Verify the model, then run the simulation (F6)") : reason);
    runNote_->setText(reason.isEmpty() ? QStringLiteral("Neutron and photon transport use continuous-energy data. Electron, positron and ion transport are active only when enabled in Setup.") : reason);
}

void RunPage::cancelCheck() {
    if (cancel_) cancel_->store(true);
}

void RunPage::showResult(const CheckResult& r) {
    list_->clear();
    const auto& pal = theme::palette();
    for (const CheckIssue& issue : r.issues) {
        auto* item = new QListWidgetItem(list_);
        item->setText(issue.message);
        item->setData(Qt::UserRole, issue.bodyId);
        switch (issue.severity) {
        case CheckIssue::Severity::Error: item->setIcon(icons::icon(icons::Id::Error)); break;
        case CheckIssue::Severity::Warning: item->setIcon(icons::icon(icons::Id::Warning)); break;
        case CheckIssue::Severity::Info: item->setIcon(icons::icon(icons::Id::Ok)); break;
        }
        item->setSizeHint(QSize(0, 34));
    }
    const int errors = r.count(CheckIssue::Severity::Error);
    const int warnings = r.count(CheckIssue::Severity::Warning);
    if (errors == 0 && warnings == 0) {
        summary_->setText(QStringLiteral("<span style='color:%1'>All checks passed</span>").arg(pal.success.name()));
    } else {
        summary_->setText(QStringLiteral("<span style='color:%1'>%2 error(s)</span> · <span style='color:%3'>%4 warning(s)</span>")
                              .arg(pal.danger.name()).arg(errors).arg(pal.warning.name()).arg(warnings));
    }
    summary_->setTextFormat(Qt::RichText);
    stage_->setText(errors == 0 ? QStringLiteral("No errors found.") : QStringLiteral("Resolve the errors listed below and repeat the check."));
}

}
