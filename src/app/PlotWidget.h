#pragma once

#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

namespace keff {

struct PlotSeries {
    QString name;
    QColor color;
    QVector<QPointF> points;
    QVector<double> sigma;
    bool dashed = false;
};

class PlotWidget : public QWidget {
    Q_OBJECT
public:
    explicit PlotWidget(QWidget* parent = nullptr);
    void setTitle(const QString& title);
    void setAxisLabels(const QString& x, const QString& y);
    void setSeries(const QVector<PlotSeries>& series);
    void setShadedUntil(double x);
    void setReferenceLine(double y, const QString& label);
    void setLogY(bool enabled);

protected:
    void paintEvent(QPaintEvent* e) override;
    QSize sizeHint() const override { return {460, 300}; }
    QSize minimumSizeHint() const override { return {200, 190}; }

private:
    QString title_;
    QString xLabel_;
    QString yLabel_;
    QVector<PlotSeries> series_;
    double shadedUntil_ = 0.0;
    bool hasReference_ = false;
    double reference_ = 0.0;
    QString referenceLabel_;
    bool logY_ = false;
};

class SliceView : public QWidget {
    Q_OBJECT
public:
    explicit SliceView(QWidget* parent = nullptr);
    void setData(const QVector<double>& values, const QVector<double>& sigma, int columns, int rows, double x0, double x1, double y0, double y1,
                 const QString& xName, const QString& yName, bool logScale, bool showError);
    void setOutline(const QVector<QLineF>& lines);
    void setOutlineVisible(bool visible);
    void setPinned(int column, int row);

signals:
    void cellPicked(int column, int row);

protected:
    void paintEvent(QPaintEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void leaveEvent(QEvent* e) override;
    QSize sizeHint() const override { return {520, 420}; }
    QSize minimumSizeHint() const override { return {240, 200}; }

private:
    QRectF imageRect() const;

    QVector<double> values_;
    QVector<double> sigma_;
    int columns_ = 0;
    int rows_ = 0;
    double x0_ = 0, x1_ = 1, y0_ = 0, y1_ = 1;
    QString xName_;
    QString yName_;
    bool log_ = false;
    bool error_ = false;
    double lo_ = 0.0;
    double hi_ = 1.0;
    QImage image_;
    int hoverColumn_ = -1;
    int hoverRow_ = -1;
    QVector<QLineF> outline_;
    bool outlineVisible_ = false;
    int pinnedColumn_ = -1;
    int pinnedRow_ = -1;
};

QColor jetColor(double v);

}
