#pragma once

#include <QLabel>
#include <QSlider>
#include <QTimer>
#include <QToolButton>

#include "app/Document.h"

namespace keff {

class PlaybackBar : public QWidget {
    Q_OBJECT
public:
    explicit PlaybackBar(Document* doc, QWidget* parent = nullptr);

private:
    void refreshRange();
    void tick();
    void setFraction(double f);
    double fraction() const;

    Document* doc_;
    QToolButton* play_;
    QToolButton* back_;
    QToolButton* forward_;
    QSlider* slider_;
    QLabel* label_;
    QTimer timer_;
    bool updating_ = false;
};

}
