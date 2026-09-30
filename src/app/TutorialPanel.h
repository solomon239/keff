#pragma once

#include <QFrame>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QPointer>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>
#include <vector>

#include "app/Document.h"
#include "app/Widgets.h"
#include "model/Tutorial.h"

namespace keff {

class HighlightOverlay : public QWidget {
    Q_OBJECT
public:
    explicit HighlightOverlay(QWidget* parent);
    void flash(QWidget* target);

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    QVariantAnimation anim_;
    QPointer<QWidget> target_;
};

class TutorialPanel : public QFrame {
    Q_OBJECT
public:
    explicit TutorialPanel(QWidget* parent = nullptr);

    void start(const Tutorial& tutorial);
    void setDocument(Document* doc);
    const Tutorial& tutorial() const { return tutorial_; }
    int stepIndex() const { return index_; }
    int stepCount() const { return tutorial_.steps.size(); }
    bool stepDone(int i) const { return i >= 0 && i < static_cast<int>(done_.size()) && done_[i]; }
    int doneCount() const;
    bool onSummary() const { return index_ >= tutorial_.steps.size(); }
    void goTo(int index);
    void refresh();
    QWidget* findTarget(const QString& objectName) const;
    void showWhere();

signals:
    void closeRequested();
    void showPageRequested(const QString& page);
    void openSolutionRequested(const QString& resourcePath);

private:
    void build();
    void render();
    TutorialContext context() const;
    QString stepText(const TutorialStep& s) const;
    QString summaryText() const;

    Tutorial tutorial_;
    QPointer<Document> doc_;
    int index_ = 0;
    std::vector<bool> done_;
    std::vector<bool> visited_;
    bool showAnswers_ = false;
    bool showHint_ = false;
    QLabel* kicker_;
    QLabel* title_;
    QLabel* progressText_;
    QProgressBar* progress_;
    QLabel* stepTitle_;
    QLabel* status_;
    AutoText* body_;
    AutoText* note_;
    QToolButton* hintButton_;
    QPushButton* back_;
    QPushButton* next_;
    QPushButton* where_;
    QPushButton* finished_;
    QPushButton* answers_;
    QToolButton* close_;
    QTimer poll_;
    HighlightOverlay* overlay_ = nullptr;
};

}
