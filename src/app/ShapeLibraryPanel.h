#pragma once

#include <QToolButton>
#include <QWidget>

namespace keff {

class ShapeButton : public QToolButton {
    Q_OBJECT
public:
    ShapeButton(const QString& payload, const QString& label, const QIcon& icon, QWidget* parent = nullptr);

protected:
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;

private:
    QString payload_;
    QPoint pressPos_;
};

class ShapeLibraryPanel : public QWidget {
    Q_OBJECT
public:
    explicit ShapeLibraryPanel(QWidget* parent = nullptr);

signals:
    void addRequested(const QString& payload);
};

}
