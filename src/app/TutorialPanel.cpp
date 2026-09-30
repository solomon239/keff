#include "app/TutorialPanel.h"

#include <QAbstractScrollArea>
#include <QHBoxLayout>
#include <QPainter>
#include <QScrollArea>
#include <QVBoxLayout>

#include "app/Theme.h"
#include "app/Widgets.h"

namespace keff {

namespace {

QString escape(const QString& s) { return s.toHtmlEscaped(); }

QString paragraphs(const QString& s) {
    QStringList out;
    for (const QString& p : s.split(QStringLiteral("\n\n"), Qt::SkipEmptyParts)) out << QStringLiteral("<p style='margin:0 0 6px 0'>%1</p>").arg(escape(p.trimmed()).replace(QLatin1Char('\n'), QStringLiteral("<br>")));
    return out.join(QString());
}

}

HighlightOverlay::HighlightOverlay(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    hide();
    anim_.setStartValue(0.0);
    anim_.setEndValue(1.0);
    anim_.setDuration(2400);
    anim_.setEasingCurve(QEasingCurve::Linear);
    connect(&anim_, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(&anim_, &QVariantAnimation::finished, this, [this] { hide(); });
}

void HighlightOverlay::flash(QWidget* target) {
    if (!target || !parentWidget()) return;
    target_ = target;
    const QPoint tl = target->mapTo(parentWidget(), QPoint(0, 0));
    QRect r(tl, target->size());
    r.adjust(-4, -4, 4, 4);
    r = r.intersected(parentWidget()->rect());
    setGeometry(r);
    raise();
    show();
    anim_.stop();
    anim_.start();
}

void HighlightOverlay::paintEvent(QPaintEvent*) {
    const double t = anim_.currentValue().toDouble();
    const double pulse = 0.5 + 0.5 * std::cos(t * 3.14159265 * 6.0);
    const double fade = t > 0.8 ? (1.0 - t) / 0.2 : 1.0;
    QColor c = theme::palette().selection;
    c.setAlphaF(std::clamp((0.45 + 0.55 * pulse) * fade, 0.0, 1.0));
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c, 3));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 6, 6);
}

TutorialPanel::TutorialPanel(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("tutorialPanel"));
    build();
    poll_.setInterval(600);
    connect(&poll_, &QTimer::timeout, this, &TutorialPanel::refresh);
}

void TutorialPanel::build() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(14, 12, 14, 12);
    outer->setSpacing(8);

    auto* top = new QHBoxLayout;
    kicker_ = new QLabel(QStringLiteral("Tutorial"));
    kicker_->setProperty("muted", true);
    close_ = new QToolButton;
    close_->setText(QStringLiteral("×"));
    close_->setToolTip(QStringLiteral("Close the tutorial. The project is not modified."));
    close_->setAutoRaise(true);
    close_->setObjectName(QStringLiteral("tutorialClose"));
    top->addWidget(kicker_, 1);
    top->addWidget(close_);
    outer->addLayout(top);

    title_ = new QLabel;
    title_->setWordWrap(true);
    title_->setObjectName(QStringLiteral("tutorialTitle"));
    outer->addWidget(title_);

    progress_ = new QProgressBar;
    progress_->setTextVisible(false);
    progress_->setFixedHeight(6);
    progressText_ = new QLabel;
    progressText_->setProperty("muted", true);
    outer->addWidget(progress_);
    outer->addWidget(progressText_);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* card = new QWidget;
    auto* cl = new QVBoxLayout(card);
    cl->setContentsMargins(16, 14, 16, 14);
    cl->setSpacing(10);
    stepTitle_ = new QLabel;
    stepTitle_->setWordWrap(true);
    stepTitle_->setObjectName(QStringLiteral("tutorialStepTitle"));
    status_ = new QLabel;
    status_->setWordWrap(true);
    body_ = new AutoText;
    hintButton_ = new QToolButton;
    hintButton_->setText(QStringLiteral("Show Note"));
    hintButton_->setCheckable(true);
    hintButton_->setAutoRaise(true);
    note_ = new AutoText;
    cl->addWidget(stepTitle_);
    cl->addWidget(status_);
    cl->addWidget(body_);
    cl->addWidget(hintButton_, 0, Qt::AlignLeft);
    cl->addWidget(note_);
    cl->addStretch(1);
    scroll->setWidget(card);
    outer->addWidget(scroll, 1);

    where_ = new QPushButton(QStringLiteral("Locate Control"));
    where_->setToolTip(QStringLiteral("Highlight the control referenced by this step"));
    where_->setObjectName(QStringLiteral("tutorialWhere"));
    answers_ = new QPushButton(QStringLiteral("Show Answers"));
    answers_->setObjectName(QStringLiteral("tutorialAnswers"));
    finished_ = new QPushButton(QStringLiteral("Open Reference Model"));
    finished_->setObjectName(QStringLiteral("tutorialFinished"));
    finished_->setToolTip(QStringLiteral("Open a complete reference version of this model in a new tab. The current project is not modified."));
    back_ = new QPushButton(QStringLiteral("Previous"));
    back_->setObjectName(QStringLiteral("tutorialBack"));
    next_ = new QPushButton(QStringLiteral("Next"));
    next_->setProperty("primary", true);
    next_->setObjectName(QStringLiteral("tutorialNext"));
    outer->addWidget(where_);
    outer->addWidget(answers_);
    outer->addWidget(finished_);
    auto* nav = new QHBoxLayout;
    nav->addWidget(back_);
    nav->addWidget(next_, 1);
    outer->addLayout(nav);

    connect(close_, &QToolButton::clicked, this, &TutorialPanel::closeRequested);
    connect(back_, &QPushButton::clicked, this, [this] { goTo(index_ - 1); });
    connect(next_, &QPushButton::clicked, this, [this] { goTo(index_ + 1); });
    connect(where_, &QPushButton::clicked, this, &TutorialPanel::showWhere);
    connect(finished_, &QPushButton::clicked, this, [this] { emit openSolutionRequested(tutorial_.solution); });
    connect(hintButton_, &QToolButton::toggled, this, [this](bool on) {
        showHint_ = on;
        render();
    });
    connect(answers_, &QPushButton::clicked, this, [this] {
        showAnswers_ = !showAnswers_;
        render();
    });
}

void TutorialPanel::start(const Tutorial& tutorial) {
    tutorial_ = tutorial;
    index_ = 0;
    done_.assign(tutorial.steps.size(), false);
    visited_.assign(tutorial.steps.size(), false);
    showAnswers_ = false;
    showHint_ = false;
    title_->setText(tutorial.title);
    kicker_->setText(tutorialAudienceTitle(tutorial.audience) + QStringLiteral(" tutorial"));
    finished_->setVisible(!tutorial.solution.isEmpty());
    poll_.start();
    refresh();
    render();
}

void TutorialPanel::setDocument(Document* doc) {
    if (doc_ == doc) return;
    if (doc_) disconnect(doc_, nullptr, this, nullptr);
    doc_ = doc;
    if (doc_) {
        connect(doc_, &Document::projectChanged, this, &TutorialPanel::refresh);
        connect(doc_, &Document::resultsChanged, this, &TutorialPanel::refresh);
    }
    refresh();
    render();
}

TutorialContext TutorialPanel::context() const {
    TutorialContext c;
    if (!doc_) return c;
    c.project = doc_->project().toJson();
    c.hasResults = doc_->results() != nullptr;
    c.resultsCurrent = c.hasResults;
    return c;
}

int TutorialPanel::doneCount() const {
    int n = 0;
    for (bool b : done_) n += b ? 1 : 0;
    return n;
}

void TutorialPanel::refresh() {
    if (tutorial_.steps.isEmpty()) return;
    const TutorialContext ctx = context();
    bool changed = false;
    for (int i = 0; i < tutorial_.steps.size(); ++i) {
        const QJsonObject& check = tutorial_.steps[i].check;
        const bool now = check.isEmpty() ? visited_[i] : (doc_ && evaluateCheck(check, ctx));
        if (now != done_[i]) {
            done_[i] = now;
            changed = true;
        }
    }
    if (changed) render();
}

void TutorialPanel::goTo(int index) {
    index = std::clamp(index, 0, static_cast<int>(tutorial_.steps.size()));
    if (index_ < tutorial_.steps.size()) visited_[index_] = true;
    index_ = index;
    showHint_ = false;
    showAnswers_ = false;
    refresh();
    render();
    if (index_ < tutorial_.steps.size() && !tutorial_.steps[index_].page.isEmpty()) emit showPageRequested(tutorial_.steps[index_].page);
}

QString TutorialPanel::stepText(const TutorialStep& s) const {
    QString html;
    if (!s.predict.isEmpty()) {
        html += QStringLiteral("<div style='background:%1; padding:10px; margin-bottom:8px'><b>Before running:</b> %2</div>").arg(theme::palette().accentSoft.name(), escape(s.predict));
    }
    html += paragraphs(s.instruction);
    html += QStringLiteral("<p style='margin:6px 0 0 0; color:%1'><b>Rationale:</b> %2</p>").arg(theme::palette().textMuted.name(), escape(s.why));
    return html;
}

QString TutorialPanel::summaryText() const {
    QString html;
    if (!tutorial_.questions.isEmpty()) {
        html += QStringLiteral("<p>Tutorial complete. Answer the following questions before displaying the answers.</p><ol style='margin-left:-18px'>");
        for (const TutorialQuestion& q : tutorial_.questions) {
            html += QStringLiteral("<li style='margin-bottom:6px'>%1").arg(escape(q.question));
            if (showAnswers_) html += QStringLiteral("<br><span style='color:%1'>%2</span>").arg(theme::palette().success.name(), escape(q.answer));
            html += QStringLiteral("</li>");
        }
        html += QStringLiteral("</ol>");
    } else {
        html += QStringLiteral("<p>Tutorial complete.</p>");
    }
    if (!tutorial_.caveats.isEmpty()) {
        html += QStringLiteral("<div style='background:%1; padding:10px'><b>%2</b> %3</div>").arg(theme::palette().panelRaised.name(), tutorial_.audience == QLatin1String("public") ? QStringLiteral("Model limitations:") : QStringLiteral("Limitations:"), escape(tutorial_.caveats));
    }
    return html;
}

void TutorialPanel::render() {
    const int n = tutorial_.steps.size();
    if (n == 0) return;
    progress_->setRange(0, n);
    progress_->setValue(doneCount());
    const bool summary = index_ >= n;
    progressText_->setText(summary ? QStringLiteral("%1 of %2 steps complete").arg(doneCount()).arg(n) : QStringLiteral("Step %1 of %2 · %3 complete").arg(index_ + 1).arg(n).arg(doneCount()));
    back_->setEnabled(index_ > 0);
    next_->setEnabled(!summary);
    next_->setText(index_ == n - 1 ? QStringLiteral("Finish") : QStringLiteral("Next"));
    answers_->setVisible(summary && !tutorial_.questions.isEmpty());
    answers_->setText(showAnswers_ ? QStringLiteral("Hide Answers") : QStringLiteral("Show Answers"));
    hintButton_->setVisible(!summary);
    note_->setVisible(!summary && showHint_);
    if (summary) {
        stepTitle_->setText(tutorial_.questions.isEmpty() ? QStringLiteral("Tutorial Complete") : QStringLiteral("Review Questions"));
        status_->clear();
        status_->setVisible(false);
        body_->setText(summaryText());
        where_->setVisible(false);
        return;
    }
    const TutorialStep& s = tutorial_.steps[index_];
    stepTitle_->setText(s.title);
    status_->setVisible(true);
    const bool done = done_[index_];
    if (s.check.isEmpty()) {
        status_->setText(QStringLiteral("<span style='color:%1'>Review, then select Next</span>").arg(theme::palette().textMuted.name()));
    } else {
        status_->setText(done ? QStringLiteral("<span style='color:%1'>Complete</span>").arg(theme::palette().success.name())
                              : QStringLiteral("<span style='color:%1'>Incomplete</span>").arg(theme::palette().textMuted.name()));
    }
    body_->setText(stepText(s));
    hintButton_->blockSignals(true);
    hintButton_->setChecked(showHint_);
    hintButton_->blockSignals(false);
    hintButton_->setText(showHint_ ? QStringLiteral("Hide Note") : QStringLiteral("Show Note"));
    hintButton_->setVisible(!s.hint.isEmpty());
    note_->setText(QStringLiteral("<div style='background:%1; padding:10px'><b>Note:</b> %2</div>").arg(theme::palette().panelRaised.name(), escape(s.hint)));
    note_->setVisible(showHint_ && !s.hint.isEmpty());
    where_->setVisible(!s.target.isEmpty());
}

QWidget* TutorialPanel::findTarget(const QString& objectName) const {
    QWidget* root = window();
    if (!root) return nullptr;
    const auto found = root->findChildren<QWidget*>(objectName);
    for (QWidget* w : found) {
        for (QWidget* p = w->parentWidget(); p; p = p->parentWidget()) {
            if (auto* section = qobject_cast<Section*>(p)) {
                if (!section->isExpanded()) section->setExpanded(true);
            }
        }
        if (w->isVisibleTo(root) && w->isVisible()) return w;
    }
    return nullptr;
}

void TutorialPanel::showWhere() {
    if (onSummary()) return;
    const TutorialStep& s = tutorial_.steps[index_];
    if (s.target.isEmpty()) return;
    if (!s.page.isEmpty()) emit showPageRequested(s.page);
    QWidget* target = findTarget(s.target);
    if (!target) {
        note_->setText(QStringLiteral("<div style='background:%1; padding:10px'>The control is not visible. Open the %2 page of the project first.</div>").arg(theme::palette().panelRaised.name(), escape(s.page.isEmpty() ? QStringLiteral("relevant") : s.page)));
        note_->setVisible(true);
        return;
    }
    for (QWidget* p = target->parentWidget(); p; p = p->parentWidget()) {
        if (auto* sa = qobject_cast<QScrollArea*>(p)) sa->ensureWidgetVisible(target, 20, 20);
    }
    QWidget* top = window();
    if (!overlay_ || overlay_->parentWidget() != top) overlay_ = new HighlightOverlay(top);
    overlay_->flash(target);
}

}
