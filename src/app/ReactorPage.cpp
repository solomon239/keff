#include "app/ReactorPage.h"

#include <QGridLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <QShowEvent>
#include <algorithm>
#include <cmath>
#include <deque>

#include "app/Icons.h"
#include "app/Theme.h"

namespace keff {

class PowerGauge : public QWidget {
public:
    explicit PowerGauge(QWidget* parent = nullptr) : QWidget(parent) { setMinimumSize(250, 196); }
    void setPower(double p, bool tripped) {
        power_ = p;
        tripped_ = tripped;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto& pal = theme::palette();
        const QRectF r = rect();
        const qreal side = std::min<qreal>(r.width() - 24, 220.0);
        const QPointF c(r.center().x(), r.top() + 10 + side * 0.5);
        const qreal R = side * 0.5;
        const QRectF arc(c.x() - R, c.y() - R, 2 * R, 2 * R);
        const double maxValue = 125.0;
        const double startDeg = 210.0, spanDeg = 240.0;
        auto angleFor = [&](double v) { return startDeg - spanDeg * std::clamp(v, 0.0, maxValue) / maxValue; };
        auto stroke = [&](double v0, double v1, const QColor& col, qreal w) {
            QPen pen(col, w, Qt::SolidLine, Qt::FlatCap);
            p.setPen(pen);
            p.drawArc(arc.adjusted(w / 2, w / 2, -w / 2, -w / 2), static_cast<int>(angleFor(v0) * 16), static_cast<int>((angleFor(v1) - angleFor(v0)) * 16));
        };
        stroke(0, maxValue, pal.field, 12);
        stroke(0, std::min(power_ * 100.0, 100.0), pal.accent, 12);
        if (power_ * 100.0 > 100.0) stroke(100, std::min(power_ * 100.0, 120.0), pal.warning, 12);
        if (power_ * 100.0 > 120.0) stroke(120, std::min(power_ * 100.0, maxValue), pal.danger, 12);
        p.setPen(QPen(pal.textMuted, 1.2));
        QFont tf = font();
        tf.setPointSizeF(8);
        p.setFont(tf);
        for (int v = 0; v <= 125; v += 25) {
            const double a = angleFor(v) * M_PI / 180.0;
            const QPointF p0(c.x() + (R - 16) * std::cos(a), c.y() - (R - 16) * std::sin(a));
            const QPointF p1(c.x() + (R - 22) * std::cos(a), c.y() - (R - 22) * std::sin(a));
            p.drawLine(p0, p1);
            const QPointF tp(c.x() + (R - 34) * std::cos(a), c.y() - (R - 34) * std::sin(a));
            p.drawText(QRectF(tp.x() - 16, tp.y() - 8, 32, 16), Qt::AlignCenter, QString::number(v));
        }
        const double a = angleFor(power_ * 100.0) * M_PI / 180.0;
        p.setPen(QPen(pal.text, 2.4, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c, QPointF(c.x() + (R - 26) * std::cos(a), c.y() - (R - 26) * std::sin(a)));
        p.setBrush(pal.text);
        p.drawEllipse(c, 5, 5);
        QFont vf = font();
        vf.setPointSizeF(17);
        vf.setBold(true);
        p.setFont(vf);
        p.setPen(tripped_ ? pal.danger : pal.text);
        p.drawText(QRectF(c.x() - 70, c.y() + 12, 140, 30), Qt::AlignCenter, QStringLiteral("%1 %").arg(power_ * 100.0, 0, 'f', power_ < 0.1 ? 2 : 1));
        QFont sf = font();
        sf.setPointSizeF(8);
        p.setFont(sf);
        p.setPen(pal.textMuted);
        p.drawText(QRectF(c.x() - 90, c.y() + 40, 180, 16), Qt::AlignCenter, QStringLiteral("of rated thermal power"));
    }

private:
    double power_ = 0.0;
    bool tripped_ = false;
};

class TrendPlot : public QWidget {
public:
    explicit TrendPlot(QWidget* parent = nullptr) : QWidget(parent) { setMinimumHeight(96); }
    void add(double t, double power, double withdrawn) {
        samples_.push_back({t, power, withdrawn});
        while (!samples_.empty() && t - samples_.front().t > window_) samples_.pop_front();
        update();
    }
    void clear() {
        samples_.clear();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto& pal = theme::palette();
        const QRectF plot = QRectF(34, 6, width() - 42, height() - 22);
        p.fillRect(plot, pal.field);
        p.setPen(QPen(pal.border, 1));
        for (int i = 0; i <= 4; ++i) {
            const qreal y = plot.bottom() - plot.height() * i / 4.0;
            p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        }
        QFont f = font();
        f.setPointSizeF(7.5);
        p.setFont(f);
        p.setPen(pal.textMuted);
        for (int i = 0; i <= 4; ++i) {
            const qreal y = plot.bottom() - plot.height() * i / 4.0;
            p.drawText(QRectF(0, y - 7, 30, 14), Qt::AlignRight | Qt::AlignVCenter, QString::number(i * 30));
        }
        p.drawText(QRectF(plot.left(), plot.bottom() + 2, plot.width(), 14), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Last %1 s of model time").arg(static_cast<int>(window_)));
        if (samples_.size() < 2) return;
        const double t1 = samples_.back().t;
        const double t0 = t1 - window_;
        auto path = [&](bool rods) {
            QPainterPath pp;
            bool first = true;
            for (const Sample& s : samples_) {
                const double v = rods ? s.withdrawn : s.power * 100.0;
                const QPointF pt(plot.left() + plot.width() * (s.t - t0) / window_, plot.bottom() - plot.height() * std::clamp(v, 0.0, 120.0) / 120.0);
                if (first) pp.moveTo(pt);
                else pp.lineTo(pt);
                first = false;
            }
            return pp;
        };
        p.setPen(QPen(pal.success, 1.2, Qt::DashLine));
        p.drawPath(path(true));
        p.setPen(QPen(pal.accent, 1.8));
        p.drawPath(path(false));
    }

private:
    struct Sample {
        double t, power, withdrawn;
    };
    std::deque<Sample> samples_;
    double window_ = 120.0;
};

namespace {

QString htmlEscape(const QString& s) { return s.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")); }

QLabel* valueLabel() {
    auto* l = new QLabel(QStringLiteral("-"));
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    l->setStyleSheet(QStringLiteral("font-weight: 600;"));
    return l;
}

}

ReactorPage::ReactorPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    buildHeader(root);
    auto* body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    auto* controlScroll = new QScrollArea;
    controlScroll->setWidgetResizable(true);
    controlScroll->setFrameShape(QFrame::NoFrame);
    controlScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    controlScroll->setFixedWidth(308);
    controlScroll->setWidget(buildControls());
    body->addWidget(controlScroll);
    view_ = new ReactorView;
    body->addWidget(view_, 1);
    body->addWidget(buildSidebar());
    root->addLayout(body, 1);

    connect(view_, &ReactorView::partClicked, this, [this](ReactorPart part) {
        if (!tourActive()) selectPart(part);
    });
    connect(view_, &ReactorView::rodDragged, this, [this](double ins) {
        applySliderTarget(static_cast<int>(std::lround((1.0 - ins) * 100.0)));
    });
    connect(&timer_, &QTimer::timeout, this, &ReactorPage::tick);
    timer_.setInterval(33);
    kinetics_.reset();
    setSliderSilently(static_cast<int>(std::lround((1.0 - kinetics_.state().rodInsertion) * 100.0)));
    view_->setRodInsertion(kinetics_.state().rodInsertion);
    view_->setPower(kinetics_.state().power);
    refreshReadouts();
}

void ReactorPage::buildHeader(QVBoxLayout* root) {
    auto* bar = new QFrame;
    bar->setProperty("card", true);
    auto* h = new QHBoxLayout(bar);
    h->setContentsMargins(12, 8, 12, 8);
    h->setSpacing(10);
    auto* back = new QPushButton(QStringLiteral("Back to Home"));
    back->setObjectName(QStringLiteral("reactorBack"));
    connect(back, &QPushButton::clicked, this, &ReactorPage::backRequested);
    auto* title = headingLabel(QStringLiteral("Reactor Model"));
    auto* sub = mutedLabel(reactorModelDescription());
    sub->setWordWrap(false);
    auto* reset = new QPushButton(QStringLiteral("Reset view"));
    connect(reset, &QPushButton::clicked, this, [this] { view_->resetView(); });
    tourButton_ = new QPushButton(QStringLiteral("Guided tour"));
    tourButton_->setObjectName(QStringLiteral("reactorTour"));
    connect(tourButton_, &QPushButton::clicked, this, &ReactorPage::startTour);
    h->addWidget(back);
    h->addSpacing(8);
    h->addWidget(title);
    h->addWidget(sub);
    h->addStretch(1);
    h->addWidget(reset);
    h->addWidget(tourButton_);
    root->addWidget(bar);
}

QWidget* ReactorPage::buildControls() {
    auto* host = new QWidget;
    host->setMinimumWidth(280);
    auto* col = new QVBoxLayout(host);
    col->setContentsMargins(12, 10, 12, 10);
    col->setSpacing(8);
    col->addWidget(headingLabel(QStringLiteral("Reactor power")));
    gauge_ = new PowerGauge;
    col->addWidget(gauge_);
    statusLabel_ = new QLabel;
    statusLabel_->setAlignment(Qt::AlignCenter);
    statusLabel_->setWordWrap(true);
    col->addWidget(statusLabel_);

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(3);
    thermalValue_ = valueLabel();
    keffValue_ = valueLabel();
    rhoValue_ = valueLabel();
    periodValue_ = valueLabel();
    tempValue_ = valueLabel();
    const QPair<QString, QLabel*> rows[] = {{QStringLiteral("Thermal power"), thermalValue_}, {QStringLiteral("Effective multiplication factor"), keffValue_}, {QStringLiteral("Reactivity"), rhoValue_}, {QStringLiteral("Reactor period"), periodValue_}, {QStringLiteral("Coolant temperature rise"), tempValue_}};
    int r = 0;
    for (const auto& row : rows) {
        auto* name = mutedLabel(row.first);
        grid->addWidget(name, r, 0);
        grid->addWidget(row.second, r, 1);
        ++r;
    }
    col->addLayout(grid);

    rodBox_ = new QWidget;
    auto* rb = new QVBoxLayout(rodBox_);
    rb->setContentsMargins(0, 6, 0, 0);
    rb->setSpacing(5);
    auto* rh = new QLabel(QStringLiteral("Control rod position"));
    rh->setProperty("subheading", true);
    rb->addWidget(rh);
    auto* srow = new QHBoxLayout;
    rodSlider_ = new QSlider(Qt::Horizontal);
    rodSlider_->setRange(0, 100);
    rodSlider_->setTickPosition(QSlider::TicksBelow);
    rodSlider_->setTickInterval(10);
    rodSlider_->setObjectName(QStringLiteral("rodSlider"));
    rodSlider_->setToolTip(QStringLiteral("Percentage of the rod stroke withdrawn from the core. 0 % is fully inserted."));
    rodValue_ = new QLabel;
    rodValue_->setMinimumWidth(46);
    rodValue_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    rodValue_->setStyleSheet(QStringLiteral("font-weight: 600;"));
    srow->addWidget(rodSlider_, 1);
    srow->addWidget(rodValue_);
    rb->addLayout(srow);
    rodActual_ = mutedLabel(QString());
    rb->addWidget(rodActual_);
    auto* brow = new QHBoxLayout;
    scramButton_ = new QPushButton(QStringLiteral("SCRAM"));
    scramButton_->setObjectName(QStringLiteral("scramButton"));
    scramButton_->setToolTip(QStringLiteral("Insert all control rods at trip speed"));
    resetButton_ = new QPushButton(QStringLiteral("Reset trip"));
    resetButton_->setObjectName(QStringLiteral("resetTripButton"));
    brow->addWidget(scramButton_);
    brow->addWidget(resetButton_);
    rb->addLayout(brow);
    col->addWidget(rodBox_);
    col->addWidget(mutedLabel(QStringLiteral("Withdrawn fraction of the rod stroke (dashed) and reactor power (solid)")));
    trend_ = new TrendPlot;
    col->addWidget(trend_);
    col->addStretch(1);

    connect(rodSlider_, &QSlider::valueChanged, this, [this](int v) {
        if (!updatingSlider_) applySliderTarget(v);
    });
    connect(scramButton_, &QPushButton::clicked, this, [this] {
        kinetics_.scram();
        setSliderSilently(0);
        refreshReadouts();
    });
    connect(resetButton_, &QPushButton::clicked, this, [this] {
        kinetics_.resetTrip();
        refreshReadouts();
    });
    return host;
}

QWidget* ReactorPage::buildSidebar() {
    auto* host = new QWidget;
    host->setFixedWidth(340);
    auto* col = new QVBoxLayout(host);
    col->setContentsMargins(10, 10, 12, 10);
    col->setSpacing(8);

    tourCard_ = new QFrame;
    tourCard_->setProperty("card", true);
    tourCard_->setObjectName(QStringLiteral("tourCard"));
    auto* tc = new QVBoxLayout(tourCard_);
    tc->setContentsMargins(12, 10, 12, 10);
    tc->setSpacing(6);
    tourStep_ = mutedLabel(QString());
    tourTitle_ = new QLabel;
    tourTitle_->setProperty("subheading", true);
    tourTitle_->setWordWrap(true);
    tourBody_ = new QLabel;
    tourBody_->setWordWrap(true);
    tourBody_->setTextFormat(Qt::RichText);
    tourBody_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    tourTask_ = new QLabel;
    tourTask_->setWordWrap(true);
    tourTask_->setTextFormat(Qt::RichText);
    tourTask_->setStyleSheet(QStringLiteral("background: %1; padding: 8px; border-radius: 2px;").arg(theme::palette().accentSoft.name()));
    tourProgress_ = new QProgressBar;
    tourProgress_->setTextVisible(false);
    tourProgress_->setFixedHeight(5);
    auto* tb = new QHBoxLayout;
    tourSkip_ = new QPushButton(QStringLiteral("Skip tutorial"));
    tourSkip_->setObjectName(QStringLiteral("tourSkip"));
    tourBack_ = new QPushButton(QStringLiteral("Back"));
    tourBack_->setObjectName(QStringLiteral("tourBack"));
    tourNext_ = new QPushButton(QStringLiteral("Next"));
    tourNext_->setObjectName(QStringLiteral("tourNext"));
    tourNext_->setProperty("primary", true);
    tb->addWidget(tourSkip_);
    tb->addStretch(1);
    tb->addWidget(tourBack_);
    tb->addWidget(tourNext_);
    tc->addWidget(tourStep_);
    tc->addWidget(tourTitle_);
    tc->addWidget(tourBody_);
    tc->addWidget(tourTask_);
    tc->addWidget(tourProgress_);
    tc->addLayout(tb);
    col->addWidget(tourCard_);

    col->addWidget(headingLabel(QStringLiteral("Components")));
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    listHost_ = new QWidget;
    auto* lc = new QVBoxLayout(listHost_);
    lc->setContentsMargins(0, 0, 4, 0);
    lc->setSpacing(6);
    const auto& infos = reactorPartInfo();
    for (int i = 0; i < infos.size(); ++i) {
        const ReactorPartInfo& info = infos[i];
        auto* sec = new Section(info.name);
        sec->setCard(true);
        sec->setObjectName(QStringLiteral("part_%1").arg(static_cast<int>(info.part)));
        QString html = QStringLiteral("<p><b>%1</b></p><p><b>Function</b><br>%2</p><p><b>Operating principle</b><br>%3</p>").arg(htmlEscape(info.summary), htmlEscape(info.function), htmlEscape(info.operation));
        html += QStringLiteral("<p><b>Typical data</b></p><table cellpadding='2'>");
        for (const auto& kv : info.data) html += QStringLiteral("<tr><td style='color:#a3a3a3'>%1</td><td>%2</td></tr>").arg(htmlEscape(kv.first), htmlEscape(kv.second));
        html += QStringLiteral("</table>");
        auto* text = new QLabel(html);
        text->setWordWrap(true);
        text->setTextFormat(Qt::RichText);
        text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        sec->body()->addWidget(text);
        lc->addWidget(sec);
        sections_.push_back(sec);
        connect(sec, &Section::toggled, this, [this, i](bool expanded) {
            if (expanded && !tourActive()) selectPart(reactorPartInfo()[i].part);
        });
    }
    lc->addStretch(1);
    scroll->setWidget(listHost_);
    col->addWidget(scroll, 1);

    connect(tourSkip_, &QPushButton::clicked, this, &ReactorPage::endTour);
    connect(tourBack_, &QPushButton::clicked, this, [this] { goToStep(tourIndex_ - 1); });
    connect(tourNext_, &QPushButton::clicked, this, [this] {
        if (tourIndex_ + 1 >= reactorTour().size()) endTour();
        else goToStep(tourIndex_ + 1);
    });
    tourCard_->hide();
    return host;
}

void ReactorPage::selectPart(ReactorPart part) {
    view_->setSelectedPart(part);
    if (part == ReactorPart::None) return;
    view_->focusOn(part);
    const auto& infos = reactorPartInfo();
    for (int i = 0; i < infos.size(); ++i) {
        const bool match = infos[i].part == part;
        if (sections_[static_cast<size_t>(i)]->isExpanded() != match) {
            sections_[static_cast<size_t>(i)]->blockSignals(true);
            sections_[static_cast<size_t>(i)]->setExpanded(match);
            sections_[static_cast<size_t>(i)]->blockSignals(false);
        }
    }
    for (int i = 0; i < infos.size(); ++i)
        if (infos[i].part == part)
            if (auto* sa = listHost_->parentWidget() ? qobject_cast<QScrollArea*>(listHost_->parentWidget()->parentWidget()) : nullptr) sa->ensureWidgetVisible(sections_[static_cast<size_t>(i)], 0, 40);
}

void ReactorPage::setSliderSilently(int value) {
    updatingSlider_ = true;
    rodSlider_->setValue(value);
    updatingSlider_ = false;
}

void ReactorPage::applySliderTarget(int withdrawn) {
    withdrawn = std::clamp(withdrawn, 0, 100);
    setSliderSilently(withdrawn);
    kinetics_.setRodTarget(1.0 - withdrawn / 100.0);
}

void ReactorPage::setRodControlsEnabled(bool enabled) {
    rodBox_->setEnabled(enabled);
    view_->setRodsInteractive(enabled);
}

void ReactorPage::startTour() {
    kinetics_.reset();
    setSliderSilently(static_cast<int>(std::lround((1.0 - kinetics_.state().rodInsertion) * 100.0)));
    trend_->clear();
    view_->resetView();
    tourCard_->show();
    for (auto* s : sections_) {
        s->blockSignals(true);
        s->setExpanded(false);
        s->blockSignals(false);
    }
    listHost_->setEnabled(false);
    view_->setPickingEnabled(false);
    tourButton_->setEnabled(false);
    goToStep(0);
}

void ReactorPage::endTour() {
    tourIndex_ = -1;
    tourCard_->hide();
    listHost_->setEnabled(true);
    view_->setPickingEnabled(true);
    setRodControlsEnabled(true);
    tourButton_->setEnabled(true);
    view_->setSelectedPart(ReactorPart::None);
    view_->focusOn(ReactorPart::None);
}

void ReactorPage::goToStep(int index) {
    const int n = reactorTour().size();
    if (index < 0 || index >= n) return;
    showStep(index);
}

void ReactorPage::showStep(int index) {
    tourIndex_ = index;
    const ReactorTourStep& step = reactorTour()[index];
    const int n = reactorTour().size();
    tourStep_->setText(QStringLiteral("Step %1 of %2").arg(index + 1).arg(n));
    tourTitle_->setText(step.title);
    tourBody_->setText(htmlEscape(step.body));
    tourProgress_->setRange(0, n - 1);
    tourProgress_->setValue(index);
    tourBack_->setEnabled(index > 0);
    taskDone_ = false;
    const bool exercise = step.kind == TourKind::WithdrawRods || step.kind == TourKind::InsertRods;
    tourTask_->setVisible(exercise);
    if (exercise) tourTask_->setText(QStringLiteral("<b>Task:</b> %1").arg(htmlEscape(step.task)));
    setRodControlsEnabled(exercise || step.kind == TourKind::Complete);
    tourNext_->setText(step.kind == TourKind::Complete ? QStringLiteral("Finish") : QStringLiteral("Next"));
    tourNext_->setEnabled(!exercise);
    view_->setSelectedPart(step.highlight);
    view_->focusOn(step.highlight);
    if (step.kind == TourKind::InsertRods && kinetics_.state().tripped) kinetics_.resetTrip();
}

void ReactorPage::updateTourCondition() {
    if (!tourActive()) return;
    const ReactorTourStep& step = reactorTour()[tourIndex_];
    if (step.kind != TourKind::WithdrawRods && step.kind != TourKind::InsertRods) return;
    const double p = kinetics_.state().power;
    const bool ok = step.kind == TourKind::WithdrawRods ? p >= 0.85 : p <= 0.25;
    if (ok && !taskDone_) {
        taskDone_ = true;
        tourTask_->setText(QStringLiteral("<b>Task completed.</b> Select Next to continue."));
        tourNext_->setEnabled(true);
    }
}

void ReactorPage::advance(double seconds) {
    kinetics_.step(seconds);
    const ReactorState& s = kinetics_.state();
    view_->setRodInsertion(s.rodInsertion);
    view_->setPower(s.power);
    if (s.tripped && rodSlider_->value() != 0) setSliderSilently(0);
    updateTourCondition();
}

void ReactorPage::tick() {
    const double dt = std::min(0.1, clock_.restart() / 1000.0);
    advance(dt);
    if (trendClock_.elapsed() > 250) {
        trendClock_.restart();
        const ReactorState& s = kinetics_.state();
        trend_->add(s.time, s.power, (1.0 - s.rodInsertion) * 100.0);
    }
    if (readoutClock_.elapsed() > 100) {
        readoutClock_.restart();
        refreshReadouts();
    }
}

void ReactorPage::refreshReadouts() {
    const ReactorState& s = kinetics_.state();
    const ReactorParameters& pr = kinetics_.parameters();
    gauge_->setPower(s.power, s.tripped);
    thermalValue_->setText(QStringLiteral("%1 MW").arg(s.power * pr.ratedPowerMW, 0, 'f', s.power < 0.01 ? 3 : 1));
    keffValue_->setText(QString::number(s.keff, 'f', 5));
    const long rhoPcm = std::lround(s.reactivity * 1.0e5);
    rhoValue_->setText(QStringLiteral("%1 pcm").arg(rhoPcm == 0 ? 0L : rhoPcm));
    if (s.period == 0.0 || std::fabs(s.period) > 600.0) periodValue_->setText(QStringLiteral("stable"));
    else periodValue_->setText(QStringLiteral("%1 s").arg(s.period, 0, 'f', 1));
    tempValue_->setText(QStringLiteral("%1 K").arg(s.temperatureRise, 0, 'f', 1));
    const double withdrawn = (1.0 - s.rodInsertion) * 100.0;
    rodValue_->setText(QStringLiteral("%1 %").arg(rodSlider_->value()));
    rodActual_->setText(QStringLiteral("Actual rod position: %1 % withdrawn").arg(withdrawn, 0, 'f', 1));
    QString status;
    QString color = theme::palette().text.name();
    if (s.tripped) {
        status = s.overpowerTrip ? QStringLiteral("Overpower trip actuated: rods inserted") : QStringLiteral("Reactor trip: rods inserted");
        color = theme::palette().danger.name();
    } else if (s.power < 0.001) {
        status = QStringLiteral("Shutdown, subcritical");
    } else if (s.reactivity > 1.0e-4) {
        status = QStringLiteral("Supercritical: power rising");
        color = theme::palette().warning.name();
    } else if (s.reactivity < -1.0e-4) {
        status = QStringLiteral("Subcritical: power falling");
        color = theme::palette().accent.name();
    } else {
        status = QStringLiteral("Critical: steady power");
        color = theme::palette().success.name();
    }
    statusLabel_->setText(status);
    statusLabel_->setStyleSheet(QStringLiteral("font-weight: 600; color: %1;").arg(color));
    resetButton_->setEnabled(s.tripped && rodBox_->isEnabled());
    scramButton_->setEnabled(!s.tripped && rodBox_->isEnabled());
}

void ReactorPage::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    clock_.start();
    readoutClock_.start();
    trendClock_.start();
    timer_.start();
}

void ReactorPage::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    timer_.stop();
}

}
