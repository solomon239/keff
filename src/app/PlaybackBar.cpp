#include "app/PlaybackBar.h"

#include <QHBoxLayout>
#include <QLabel>

#include "app/Icons.h"

namespace keff {

PlaybackBar::PlaybackBar(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    setAttribute(Qt::WA_StyledBackground, true);
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(10, 6, 10, 6);
    l->setSpacing(6);
    back_ = new QToolButton;
    back_->setIcon(icons::icon(icons::Id::StepBack));
    back_->setToolTip(QStringLiteral("Go back one time step"));
    play_ = new QToolButton;
    play_->setIcon(icons::icon(icons::Id::Play));
    play_->setCheckable(true);
    play_->setToolTip(QStringLiteral("Play the motion and timed sources (Space)"));
    forward_ = new QToolButton;
    forward_->setIcon(icons::icon(icons::Id::StepForward));
    forward_->setToolTip(QStringLiteral("Go forward one time step"));
    slider_ = new QSlider(Qt::Horizontal);
    slider_->setRange(0, 1000);
    label_ = new QLabel;
    label_->setMinimumWidth(110);
    label_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    l->addWidget(back_);
    l->addWidget(play_);
    l->addWidget(forward_);
    l->addWidget(slider_, 1);
    l->addWidget(label_);
    timer_.setInterval(33);
    connect(&timer_, &QTimer::timeout, this, &PlaybackBar::tick);
    connect(play_, &QToolButton::toggled, this, [this](bool on) {
        play_->setIcon(icons::icon(on ? icons::Id::Pause : icons::Id::Play));
        if (on) {
            if (fraction() >= 1.0) setFraction(0.0);
            timer_.start();
        } else {
            timer_.stop();
        }
    });
    connect(slider_, &QSlider::valueChanged, this, [this](int v) {
        if (updating_) return;
        setFraction(v / 1000.0);
    });
    connect(back_, &QToolButton::clicked, this, [this] {
        const SimSettings& s = doc_->project().settings;
        setFraction(fraction() - 1.0 / std::max(1, s.timeSteps));
    });
    connect(forward_, &QToolButton::clicked, this, [this] {
        const SimSettings& s = doc_->project().settings;
        setFraction(fraction() + 1.0 / std::max(1, s.timeSteps));
    });
    connect(doc_, &Document::projectChanged, this, &PlaybackBar::refreshRange);
    refreshRange();
}

double PlaybackBar::fraction() const {
    const SimSettings& s = doc_->project().settings;
    const double span = s.endTime - s.startTime;
    return span > 0 ? std::clamp((doc_->playbackTime() - s.startTime) / span, 0.0, 1.0) : 0.0;
}

void PlaybackBar::setFraction(double f) {
    const SimSettings& s = doc_->project().settings;
    f = std::clamp(f, 0.0, 1.0);
    doc_->setPlaybackTime(s.startTime + f * (s.endTime - s.startTime));
    refreshRange();
}

void PlaybackBar::refreshRange() {
    updating_ = true;
    slider_->setValue(int(fraction() * 1000.0));
    label_->setText(QStringLiteral("t = %1 s").arg(doc_->playbackTime(), 0, 'g', 5));
    updating_ = false;
}

void PlaybackBar::tick() {
    const double f = fraction() + 0.033 / 8.0;
    if (f >= 1.0) {
        setFraction(1.0);
        play_->setChecked(false);
        return;
    }
    setFraction(f);
}

}
