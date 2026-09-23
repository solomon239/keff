#pragma once

#include <QDialog>
#include <QFrame>
#include <QLineEdit>

#include "model/Project.h"

namespace keff {

class ModeCard : public QFrame {
    Q_OBJECT
public:
    ModeCard(SimMode mode, const QString& title, const QString& summary, const QString& useFor, const QString& examples, QWidget* parent = nullptr);
    void setSelected(bool selected);
    SimMode mode() const { return mode_; }

signals:
    void clicked(SimMode mode);
    void activated(SimMode mode);

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;

private:
    SimMode mode_;
};

class NewProjectDialog : public QDialog {
    Q_OBJECT
public:
    explicit NewProjectDialog(QWidget* parent = nullptr, SimMode initial = SimMode::Eigenvalue, bool changingType = false);
    SimMode mode() const { return mode_; }
    QString title() const { return title_->text().trimmed().isEmpty() ? QStringLiteral("Untitled") : title_->text().trimmed(); }

private:
    void select(SimMode mode);

    SimMode mode_;
    QLineEdit* title_;
    QList<ModeCard*> cards_;
};

}
