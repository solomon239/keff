#include "app/PlotWidget.h"

#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>
#include <cmath>

#include "app/LengthUnits.h"
#include "app/Theme.h"

namespace keff {

namespace {

double niceStep(double range, int target) {
    const double raw = range / std::max(1, target);
    const double base = std::pow(10.0, std::floor(std::log10(raw)));
    const double f = raw / base;
    if (f < 1.5) return base;
    if (f < 3.5) return 2.0 * base;
    if (f < 7.5) return 5.0 * base;
    return 10.0 * base;
}

QString formatNumber(double v) {
    if (v == 0.0) return QStringLiteral("0");
    const double a = std::abs(v);
    if (a >= 1e4 || a < 1e-3) return QString::number(v, 'e', 2);
    return QString::number(v, 'g', 5);
}

}

QColor jetColor(double v) {
    v = std::clamp(v, 0.0, 1.0);
    auto c = [](double x) { return std::clamp(1.5 - std::abs(x), 0.0, 1.0); };
    return QColor::fromRgbF(c(4.0 * v - 3.0), c(4.0 * v - 2.0), c(4.0 * v - 1.0));
}

PlotWidget::PlotWidget(QWidget* parent) : QWidget(parent) { setMinimumSize(200, 190); }

void PlotWidget::setTitle(const QString& title) {
    title_ = title;
    update();
}

void PlotWidget::setAxisLabels(const QString& x, const QString& y) {
    xLabel_ = x;
    yLabel_ = y;
    update();
}

void PlotWidget::setSeries(const QVector<PlotSeries>& series) {
    series_ = series;
    update();
}

void PlotWidget::setLogY(bool enabled) {
    logY_ = enabled;
    update();
}

void PlotWidget::setShadedUntil(double x) {
    shadedUntil_ = x;
    update();
}

void PlotWidget::setReferenceLine(double y, const QString& label) {
    hasReference_ = true;
    reference_ = y;
    referenceLabel_ = label;
    update();
}

void PlotWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QVector<PlotSeries> shownSeries = series_;
    if (logY_) {
        for (PlotSeries& s : shownSeries) {
            QVector<QPointF> points;
            QVector<double> sigma;
            for (int i = 0; i < s.points.size(); ++i) {
                const double y = s.points[i].y();
                if (!(y > 0.0)) continue;
                points.append(QPointF(s.points[i].x(), std::log10(y)));
                if (!s.sigma.isEmpty()) sigma.append(0.4342944819 * s.sigma.value(i) / y);
            }
            s.points = points;
            s.sigma = sigma;
        }
    }
    const auto& pal = theme::palette();
    p.fillRect(rect(), pal.field);
    const QFontMetrics fm(font());
    QFont boldFont = font();
    boldFont.setBold(true);
    const int rowH = fm.height() + 6;
    const bool legendRow = !shownSeries.isEmpty() && shownSeries.size() > 1;
    const double top = 6 + rowH + (legendRow ? rowH : 0) + 4;
    const double bottom = fm.height() * 2 + 14;
    const double left = fm.horizontalAdvance(QStringLiteral("-0.0000e+00")) + fm.height() + 14;
    const QRectF plot(left, top, std::max(20.0, width() - left - 14), std::max(20.0, height() - top - bottom));
    p.setPen(pal.text);
    p.setFont(boldFont);
    p.drawText(QRectF(10, 6, width() - 20, rowH), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(boldFont).elidedText(title_, Qt::ElideRight, width() - 20));
    p.setFont(font());
    if (legendRow) {
        double lx = 10;
        const double ly = 6 + rowH + rowH / 2.0;
        for (const PlotSeries& s : shownSeries) {
            const int w = fm.horizontalAdvance(s.name);
            if (lx + 22 + w > width() - 6) break;
            QPen lp(s.color, 2);
            if (s.dashed) lp.setStyle(Qt::DashLine);
            p.setPen(lp);
            p.drawLine(QPointF(lx, ly), QPointF(lx + 16, ly));
            p.setPen(pal.text);
            p.drawText(QRectF(lx + 22, ly - rowH / 2.0, w + 4, rowH), Qt::AlignLeft | Qt::AlignVCenter, s.name);
            lx += 22 + w + 18;
        }
    }

    double xmin = 1e300, xmax = -1e300, ymin = 1e300, ymax = -1e300;
    for (const PlotSeries& s : shownSeries)
        for (int i = 0; i < s.points.size(); ++i) {
            const double sg = i < s.sigma.size() ? s.sigma[i] : 0.0;
            xmin = std::min(xmin, s.points[i].x());
            xmax = std::max(xmax, s.points[i].x());
            ymin = std::min(ymin, s.points[i].y() - sg);
            ymax = std::max(ymax, s.points[i].y() + sg);
        }
    if (hasReference_ && !logY_) {
        ymin = std::min(ymin, reference_);
        ymax = std::max(ymax, reference_);
    }
    if (xmin > xmax) {
        p.setPen(pal.textMuted);
        p.drawText(plot, Qt::AlignCenter, QStringLiteral("No data yet"));
        return;
    }
    if (ymax - ymin < 1e-12) {
        ymax += 0.5;
        ymin -= 0.5;
    }
    const double pad = (ymax - ymin) * 0.08;
    ymin -= pad;
    ymax += pad;
    if (xmax - xmin < 1e-12) xmax = xmin + 1.0;
    auto mapX = [&](double x) { return plot.left() + (x - xmin) / (xmax - xmin) * plot.width(); };
    auto mapY = [&](double y) { return plot.bottom() - (y - ymin) / (ymax - ymin) * plot.height(); };

    if (shadedUntil_ > xmin) {
        QColor shade = pal.accent;
        shade.setAlpha(22);
        p.fillRect(QRectF(plot.left(), plot.top(), std::min(plot.width(), mapX(shadedUntil_) - plot.left()), plot.height()), shade);
    }
    const double ystep = logY_ ? std::max(1.0, std::ceil(niceStep(ymax - ymin, std::max(2, static_cast<int>(plot.height() / (fm.height() * 1.9)))))) : niceStep(ymax - ymin, std::max(2, static_cast<int>(plot.height() / (fm.height() * 1.9))));
    p.setPen(QPen(pal.border, 1));
    for (double y = std::ceil(ymin / ystep) * ystep; y <= ymax; y += ystep) {
        p.drawLine(QPointF(plot.left(), mapY(y)), QPointF(plot.right(), mapY(y)));
        p.setPen(pal.textMuted);
        p.drawText(QRectF(fm.height() + 8, mapY(y) - fm.height() / 2.0 - 1, plot.left() - fm.height() - 14, fm.height() + 2), Qt::AlignRight | Qt::AlignVCenter, formatNumber(logY_ ? std::pow(10.0, y) : y));
        p.setPen(QPen(pal.border, 1));
    }
    const double xstep = niceStep(xmax - xmin, std::max(2, static_cast<int>(plot.width() / (fm.horizontalAdvance(QStringLiteral("-0.0000e+00")) * 1.5))));
    for (double x = std::ceil(xmin / xstep) * xstep; x <= xmax; x += xstep) {
        p.setPen(pal.textMuted);
        p.drawText(QRectF(mapX(x) - 40, plot.bottom() + 3, 80, fm.height() + 2), Qt::AlignCenter, formatNumber(x));
    }
    p.setPen(QPen(pal.border, 1));
    p.drawRect(plot);
    p.setPen(pal.textMuted);
    p.drawText(QRectF(plot.left(), height() - fm.height() - 6, plot.width(), fm.height() + 2), Qt::AlignCenter, xLabel_);
    p.save();
    p.translate(8 + fm.height() / 2.0, plot.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-plot.height() / 2, -fm.height() / 2.0 - 1, plot.height(), fm.height() + 2), Qt::AlignCenter, yLabel_);
    p.restore();

    p.setClipRect(plot);
    if (hasReference_ && !logY_) {
        p.setPen(QPen(pal.textMuted, 1, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), mapY(reference_)), QPointF(plot.right(), mapY(reference_)));
    }
    for (const PlotSeries& s : shownSeries) {
        if (!s.sigma.isEmpty() && s.points.size() > 1) {
            QPolygonF band;
            for (int i = 0; i < s.points.size(); ++i) band << QPointF(mapX(s.points[i].x()), mapY(s.points[i].y() + s.sigma.value(i)));
            for (int i = s.points.size() - 1; i >= 0; --i) band << QPointF(mapX(s.points[i].x()), mapY(s.points[i].y() - s.sigma.value(i)));
            QColor c = s.color;
            c.setAlpha(45);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPolygon(band);
        }
        QPen pen(s.color, 1.6);
        if (s.dashed) pen.setStyle(Qt::DashLine);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        QPolygonF line;
        for (const QPointF& pt : s.points) line << QPointF(mapX(pt.x()), mapY(pt.y()));
        p.drawPolyline(line);
    }
    p.setClipping(false);

}

SliceView::SliceView(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumSize(240, 200);
    connect(&LengthUnits::instance(), &LengthUnits::changed, this, [this] { update(); });
}

void SliceView::setOutline(const QVector<QLineF>& lines) {
    outline_ = lines;
    update();
}

void SliceView::setOutlineVisible(bool visible) {
    outlineVisible_ = visible;
    update();
}

void SliceView::setPinned(int column, int row) {
    pinnedColumn_ = column;
    pinnedRow_ = row;
    update();
}

void SliceView::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || image_.isNull()) return;
    const QRectF r = imageRect();
    if (!r.contains(e->position())) return;
    const int c = std::clamp(static_cast<int>((e->position().x() - r.left()) / r.width() * columns_), 0, columns_ - 1);
    const int row = std::clamp(static_cast<int>((e->position().y() - r.top()) / r.height() * rows_), 0, rows_ - 1);
    pinnedColumn_ = c;
    pinnedRow_ = rows_ - 1 - row;
    update();
    emit cellPicked(c, rows_ - 1 - row);
}

void SliceView::setData(const QVector<double>& values, const QVector<double>& sigma, int columns, int rows, double x0, double x1, double y0, double y1,
                        const QString& xName, const QString& yName, bool logScale, bool showError) {
    values_ = values;
    sigma_ = sigma;
    columns_ = columns;
    rows_ = rows;
    x0_ = x0;
    x1_ = x1;
    y0_ = y0;
    y1_ = y1;
    xName_ = xName;
    yName_ = yName;
    log_ = logScale;
    error_ = showError;
    QVector<double> shown(values_.size());
    for (int i = 0; i < values_.size(); ++i) shown[i] = showError ? (values_[i] > 0.0 ? sigma_[i] / values_[i] : 0.0) : values_[i];
    double lo = 1e300, hi = -1e300;
    for (double v : shown) {
        if (logScale && v <= 0.0) continue;
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    if (lo > hi) {
        lo = 0.0;
        hi = 1.0;
    }
    if (!logScale && !showError) lo = std::min(lo, 0.0);
    if (hi - lo < 1e-300) hi = lo + 1.0;
    lo_ = lo;
    hi_ = hi;
    image_ = QImage(columns, rows, QImage::Format_ARGB32);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c) {
            const double v = shown[c + (rows - 1 - r) * columns];
            if (logScale && v <= 0.0) {
                image_.setPixelColor(c, r, theme::palette().field);
                continue;
            }
            const double t = logScale ? (std::log10(v) - std::log10(lo)) / std::max(1e-12, std::log10(hi) - std::log10(lo)) : (v - lo) / (hi - lo);
            image_.setPixelColor(c, r, jetColor(t));
        }
    update();
}

QRectF SliceView::imageRect() const {
    const QFontMetrics fm(font());
    const double left = fm.horizontalAdvance(QStringLiteral("-0.0000e+00")) + fm.height() + 14;
    const double right = fm.horizontalAdvance(QStringLiteral("-0.0000e+00")) + 40;
    const QRectF area(left, 12, std::max<double>(20.0, width() - left - right), std::max<double>(20.0, height() - 12 - fm.height() * 2 - 16));
    if (columns_ <= 0 || rows_ <= 0) return area;
    const double aspect = std::abs(x1_ - x0_) / std::max(1e-12, std::abs(y1_ - y0_));
    double w = area.width(), h = w / aspect;
    if (h > area.height()) {
        h = area.height();
        w = h * aspect;
    }
    return QRectF(area.left() + (area.width() - w) / 2, area.top() + (area.height() - h) / 2, w, h);
}

void SliceView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const QFontMetrics fm(font());
    const auto& pal = theme::palette();
    p.fillRect(rect(), pal.field);
    if (image_.isNull()) {
        p.setPen(pal.textMuted);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("No data"));
        return;
    }
    const QRectF r = imageRect();
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(r, image_);
    if (outlineVisible_ && !outline_.isEmpty()) {
        p.save();
        p.setClipRect(r);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(QColor(255, 255, 255, 215), 1.0));
        const double sx = r.width() / (x1_ - x0_), sy = r.height() / (y1_ - y0_);
        for (const QLineF& l : outline_)
            p.drawLine(QPointF(r.left() + (l.x1() - x0_) * sx, r.bottom() - (l.y1() - y0_) * sy), QPointF(r.left() + (l.x2() - x0_) * sx, r.bottom() - (l.y2() - y0_) * sy));
        p.restore();
    }
    if (pinnedColumn_ >= 0 && pinnedColumn_ < columns_ && pinnedRow_ >= 0 && pinnedRow_ < rows_) {
        const double cw = r.width() / columns_, ch = r.height() / rows_;
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(r.left() + pinnedColumn_ * cw, r.top() + (rows_ - 1 - pinnedRow_) * ch, cw, ch));
    }
    p.setPen(QPen(pal.border, 1));
    p.drawRect(r);
    p.setPen(pal.textMuted);
    p.drawText(QRectF(r.left() - 8, r.bottom() + 3, 90, fm.height() + 2), Qt::AlignLeft, formatNumber(LengthUnits::instance().show(x0_)));
    p.drawText(QRectF(r.right() - 82, r.bottom() + 3, 90, fm.height() + 2), Qt::AlignRight, formatNumber(LengthUnits::instance().show(x1_)));
    p.drawText(QRectF(r.left() + 90, r.bottom() + 3, std::max(10.0, r.width() - 180), fm.height() + 2), Qt::AlignCenter, xName_ + QStringLiteral(" (%1)").arg(LengthUnits::instance().symbol()));
    p.drawText(QRectF(fm.height() + 8, r.bottom() - fm.height() - 2, r.left() - fm.height() - 14, fm.height() + 2), Qt::AlignRight, formatNumber(LengthUnits::instance().show(y0_)));
    p.drawText(QRectF(fm.height() + 8, r.top(), r.left() - fm.height() - 14, fm.height() + 2), Qt::AlignRight, formatNumber(LengthUnits::instance().show(y1_)));
    p.save();
    p.translate(8 + fm.height() / 2.0, r.center().y());
    p.rotate(-90);
    p.drawText(QRectF(-r.height() / 2 + 40, -fm.height() / 2.0 - 1, std::max(10.0, r.height() - 80), fm.height() + 2), Qt::AlignCenter, yName_ + QStringLiteral(" (%1)").arg(LengthUnits::instance().symbol()));
    p.restore();

    const QRectF bar(imageRect().right() + 0 > 0 ? std::max(r.right() + 14, 0.0) : 0.0, r.top(), 14, r.height());
    for (int i = 0; i < static_cast<int>(bar.height()); ++i) {
        const double t = 1.0 - static_cast<double>(i) / std::max(1.0, bar.height() - 1);
        p.fillRect(QRectF(bar.left(), bar.top() + i, bar.width(), 1.5), jetColor(t));
    }
    p.setPen(QPen(pal.border, 1));
    p.drawRect(bar);
    p.setPen(pal.textMuted);
    const int ticks = 5;
    for (int i = 0; i < ticks; ++i) {
        const double t = static_cast<double>(i) / (ticks - 1);
        const double v = log_ ? std::pow(10.0, std::log10(lo_) + t * (std::log10(hi_) - std::log10(lo_))) : lo_ + t * (hi_ - lo_);
        p.drawText(QRectF(bar.right() + 5, bar.bottom() - t * bar.height() - fm.height() / 2.0 - 1, std::max(20.0, width() - bar.right() - 6), fm.height() + 2), Qt::AlignLeft | Qt::AlignVCenter, formatNumber(v));
    }
    if (hoverColumn_ >= 0) {
        const double cw = r.width() / columns_, ch = r.height() / rows_;
        p.setPen(QPen(Qt::white, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(r.left() + hoverColumn_ * cw, r.top() + hoverRow_ * ch, cw, ch));
    }
}

void SliceView::mouseMoveEvent(QMouseEvent* e) {
    if (image_.isNull()) return;
    const QRectF r = imageRect();
    if (!r.contains(e->position())) {
        leaveEvent(nullptr);
        return;
    }
    const int c = std::clamp(static_cast<int>((e->position().x() - r.left()) / r.width() * columns_), 0, columns_ - 1);
    const int row = std::clamp(static_cast<int>((e->position().y() - r.top()) / r.height() * rows_), 0, rows_ - 1);
    hoverColumn_ = c;
    hoverRow_ = row;
    const int index = c + (rows_ - 1 - row) * columns_;
    const double v = values_[index];
    const double s = sigma_[index];
    const double x = x0_ + (c + 0.5) * (x1_ - x0_) / columns_;
    const double y = y0_ + (rows_ - 1 - row + 0.5) * (y1_ - y0_) / rows_;
    QToolTip::showText(e->globalPosition().toPoint(),
                       QStringLiteral("%1 = %2 %8, %3 = %4 %8\nvalue %5 ± %6 (%7%)")
                           .arg(xName_, formatNumber(LengthUnits::instance().show(x)), yName_, formatNumber(LengthUnits::instance().show(y)), formatNumber(v), formatNumber(s))
                           .arg(v > 0.0 ? 100.0 * s / v : 0.0, 0, 'f', 1)
                           .arg(LengthUnits::instance().symbol()),
                       this);
    update();
}

void SliceView::leaveEvent(QEvent*) {
    hoverColumn_ = hoverRow_ = -1;
    QToolTip::hideText();
    update();
}

}
