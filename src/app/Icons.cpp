#include "app/Icons.h"

#include <QLinearGradient>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <cmath>

#include "app/Theme.h"

namespace keff::icons {

namespace {

void line(QPainter& p, double x1, double y1, double x2, double y2) { p.drawLine(QPointF(x1, y1), QPointF(x2, y2)); }

void polyline(QPainter& p, std::initializer_list<QPointF> points) {
    QVector<QPointF> v(points);
    p.drawPolyline(v.constData(), v.size());
}

void polygon(QPainter& p, std::initializer_list<QPointF> points) {
    QVector<QPointF> v(points);
    p.drawPolygon(v.constData(), v.size());
}

void drawGlyph(QPainter& p, Id id, const QColor& color, const QColor& accent) {
    QPen pen(color, 1.7, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    switch (id) {
    case Id::New:
        polyline(p, {{6, 3}, {14, 3}, {19, 8}, {19, 21}, {6, 21}, {6, 3}});
        polyline(p, {{14, 3}, {14, 8}, {19, 8}});
        line(p, 12.5, 12, 12.5, 18);
        line(p, 9.5, 15, 15.5, 15);
        break;
    case Id::Open:
        polyline(p, {{3, 7}, {3, 19}, {19, 19}, {21, 11}, {8, 11}, {6, 19}});
        polyline(p, {{3, 7}, {3, 5}, {9, 5}, {11, 7}, {18, 7}, {18, 11}});
        break;
    case Id::Save:
        polyline(p, {{4, 4}, {17, 4}, {20, 7}, {20, 20}, {4, 20}, {4, 4}});
        polyline(p, {{8, 4}, {8, 9}, {15, 9}, {15, 4}});
        polyline(p, {{8, 20}, {8, 14}, {16, 14}, {16, 20}});
        break;
    case Id::Undo:
        polyline(p, {{9, 6}, {4, 11}, {9, 16}});
        p.drawArc(QRectF(4, 7, 16, 12), 90 * 16, -180 * 16);
        line(p, 4, 11, 12, 11);
        break;
    case Id::Redo:
        polyline(p, {{15, 6}, {20, 11}, {15, 16}});
        p.drawArc(QRectF(4, 7, 16, 12), 90 * 16, 180 * 16);
        line(p, 20, 11, 12, 11);
        break;
    case Id::Cut:
        p.drawEllipse(QPointF(7, 17), 3, 3);
        p.drawEllipse(QPointF(17, 17), 3, 3);
        line(p, 8.5, 14.5, 17, 4);
        line(p, 15.5, 14.5, 7, 4);
        break;
    case Id::Copy:
        p.drawRoundedRect(QRectF(8, 8, 12, 12), 2, 2);
        polyline(p, {{16, 8}, {16, 5}, {5, 5}, {5, 16}, {8, 16}});
        break;
    case Id::Paste:
        p.drawRoundedRect(QRectF(5, 5, 14, 16), 2, 2);
        p.drawRoundedRect(QRectF(9, 3, 6, 4), 1.5, 1.5);
        line(p, 8.5, 12, 15.5, 12);
        line(p, 8.5, 16, 13, 16);
        break;
    case Id::Delete:
        line(p, 4, 7, 20, 7);
        polyline(p, {{9, 7}, {9, 4}, {15, 4}, {15, 7}});
        polyline(p, {{6, 7}, {7, 20}, {17, 20}, {18, 7}});
        line(p, 10, 11, 10, 17);
        line(p, 14, 11, 14, 17);
        break;
    case Id::Duplicate:
        p.drawRoundedRect(QRectF(4, 4, 11, 11), 2, 2);
        p.drawRoundedRect(QRectF(9, 9, 11, 11), 2, 2);
        break;
    case Id::Group:
        p.drawRoundedRect(QRectF(3, 3, 11, 11), 2, 2);
        p.drawRoundedRect(QRectF(10, 10, 11, 11), 2, 2);
        p.setPen(QPen(accent, 1.7, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.drawRect(QRectF(10, 10, 4, 4));
        break;
    case Id::Ungroup:
        p.drawRoundedRect(QRectF(3, 3, 8, 8), 2, 2);
        p.drawRoundedRect(QRectF(13, 13, 8, 8), 2, 2);
        p.setPen(QPen(color, 1.5, Qt::DashLine));
        line(p, 11, 11, 13, 13);
        break;
    case Id::Align:
        line(p, 4, 3, 4, 21);
        p.drawRoundedRect(QRectF(7, 5, 12, 5), 1.5, 1.5);
        p.drawRoundedRect(QRectF(7, 14, 8, 5), 1.5, 1.5);
        break;
    case Id::Mirror:
        p.setPen(QPen(color, 1.5, Qt::DashLine));
        line(p, 12, 3, 12, 21);
        p.setPen(pen);
        polygon(p, {{9, 6}, {3, 18}, {9, 18}});
        p.setBrush(color);
        p.setOpacity(0.55);
        polygon(p, {{15, 6}, {21, 18}, {15, 18}});
        p.setOpacity(1.0);
        break;
    case Id::Check:
        polyline(p, {{4, 12.5}, {9.5, 18}, {20, 6}});
        break;
    case Id::Run:
        p.setBrush(color);
        polygon(p, {{7, 4}, {19, 12}, {7, 20}});
        break;
    case Id::Stop:
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6, 6, 12, 12), 2, 2);
        break;
    case Id::Settings:
        p.drawEllipse(QPointF(12, 12), 3.2, 3.2);
        for (int i = 0; i < 8; ++i) {
            const double a = i * kPi / 4;
            line(p, 12 + 6.2 * std::cos(a), 12 + 6.2 * std::sin(a), 12 + 8.6 * std::cos(a), 12 + 8.6 * std::sin(a));
        }
        p.drawEllipse(QPointF(12, 12), 6.2, 6.2);
        break;
    case Id::FitView:
        polyline(p, {{4, 9}, {4, 4}, {9, 4}});
        polyline(p, {{15, 4}, {20, 4}, {20, 9}});
        polyline(p, {{20, 15}, {20, 20}, {15, 20}});
        polyline(p, {{9, 20}, {4, 20}, {4, 15}});
        p.drawRect(QRectF(9, 9, 6, 6));
        break;
    case Id::Isometric:
        polygon(p, {{12, 3}, {20, 7.5}, {20, 16.5}, {12, 21}, {4, 16.5}, {4, 7.5}});
        polyline(p, {{4, 7.5}, {12, 12}, {20, 7.5}});
        line(p, 12, 12, 12, 21);
        break;
    case Id::Top:
        p.drawRect(QRectF(5, 5, 14, 14));
        p.setBrush(accent);
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(5, 5, 14, 3.5));
        break;
    case Id::Front:
        p.drawRect(QRectF(5, 5, 14, 14));
        p.setBrush(accent);
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(5, 15.5, 14, 3.5));
        break;
    case Id::Right:
        p.drawRect(QRectF(5, 5, 14, 14));
        p.setBrush(accent);
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(15.5, 5, 3.5, 14));
        break;
    case Id::Play:
        p.setBrush(color);
        polygon(p, {{8, 5}, {19, 12}, {8, 19}});
        break;
    case Id::Pause:
        p.setBrush(color);
        p.drawRoundedRect(QRectF(6, 5, 4, 14), 1, 1);
        p.drawRoundedRect(QRectF(14, 5, 4, 14), 1, 1);
        break;
    case Id::StepBack:
        p.setBrush(color);
        polygon(p, {{18, 5}, {9, 12}, {18, 19}});
        line(p, 6, 5, 6, 19);
        break;
    case Id::StepForward:
        p.setBrush(color);
        polygon(p, {{6, 5}, {15, 12}, {6, 19}});
        line(p, 18, 5, 18, 19);
        break;
    case Id::Add:
        line(p, 12, 5, 12, 19);
        line(p, 5, 12, 19, 12);
        break;
    case Id::Remove:
        line(p, 5, 12, 19, 12);
        break;
    case Id::PointSource:
        p.setBrush(accent);
        p.drawEllipse(QPointF(12, 12), 3, 3);
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 8; ++i) {
            const double a = i * kPi / 4;
            line(p, 12 + 6 * std::cos(a), 12 + 6 * std::sin(a), 12 + 9 * std::cos(a), 12 + 9 * std::sin(a));
        }
        break;
    case Id::BeamSource:
        p.setBrush(accent);
        p.drawEllipse(QPointF(5, 12), 2.5, 2.5);
        p.setBrush(Qt::NoBrush);
        line(p, 8.5, 12, 19, 12);
        polyline(p, {{15, 8}, {19.5, 12}, {15, 16}});
        break;
    case Id::Motion:
        polyline(p, {{4, 17}, {10, 17}, {10, 11}, {16, 11}});
        polyline(p, {{13, 7}, {17.5, 11}, {13, 15}});
        p.drawEllipse(QPointF(4, 17), 1.4, 1.4);
        break;
    case Id::Eye:
        p.drawArc(QRectF(3, 3, 18, 18), 35 * 16, 110 * 16);
        p.drawArc(QRectF(3, 3, 18, 18), 215 * 16, 110 * 16);
        p.drawEllipse(QPointF(12, 12), 3, 3);
        break;
    case Id::EyeOff:
        p.drawArc(QRectF(3, 3, 18, 18), 35 * 16, 110 * 16);
        p.drawArc(QRectF(3, 3, 18, 18), 215 * 16, 110 * 16);
        line(p, 5, 19, 19, 5);
        break;
    case Id::Warning:
        p.setPen(QPen(QColor(0xff, 0xb7, 0x1b), 1.8, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        polygon(p, {{12, 4}, {21, 19.5}, {3, 19.5}});
        line(p, 12, 10, 12, 14.5);
        p.drawPoint(QPointF(12, 17));
        break;
    case Id::Error:
        p.setPen(QPen(QColor(0xe5, 0x53, 0x4b), 1.8, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        line(p, 9, 9, 15, 15);
        line(p, 15, 9, 9, 15);
        break;
    case Id::Info:
        p.setPen(QPen(QColor(0x2f, 0x86, 0xd6), 1.8, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        line(p, 12, 11, 12, 16.5);
        p.drawPoint(QPointF(12, 8));
        break;
    case Id::Ok:
        p.setPen(QPen(QColor(0x5b, 0xb9, 0x74), 1.8, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        polyline(p, {{8, 12.5}, {11, 15.5}, {16, 9}});
        break;
    case Id::Folder:
        polyline(p, {{3, 6}, {3, 19}, {21, 19}, {21, 8}, {11, 8}, {9, 6}, {3, 6}});
        break;
    case Id::Download:
        line(p, 12, 4, 12, 15);
        polyline(p, {{7, 10.5}, {12, 15.5}, {17, 10.5}});
        line(p, 5, 20, 19, 20);
        break;
    case Id::Results:
        line(p, 4, 20, 20, 20);
        p.drawRect(QRectF(5, 12, 3.5, 8));
        p.drawRect(QRectF(10.5, 6, 3.5, 14));
        p.drawRect(QRectF(16, 9, 3.5, 11));
        break;
    case Id::Setup:
        line(p, 4, 7, 20, 7);
        line(p, 4, 12, 20, 12);
        line(p, 4, 17, 20, 17);
        p.setBrush(color);
        p.drawEllipse(QPointF(9, 7), 2, 2);
        p.drawEllipse(QPointF(15, 12), 2, 2);
        p.drawEllipse(QPointF(8, 17), 2, 2);
        break;
    case Id::Build:
        polygon(p, {{12, 3}, {20, 7.5}, {20, 16.5}, {12, 21}, {4, 16.5}, {4, 7.5}});
        polyline(p, {{4, 7.5}, {12, 12}, {20, 7.5}});
        line(p, 12, 12, 12, 21);
        break;
    case Id::Import:
        line(p, 12, 15, 12, 4);
        polyline(p, {{7, 9.5}, {12, 4.5}, {17, 9.5}});
        polyline(p, {{4, 14}, {4, 20}, {20, 20}, {20, 14}});
        break;
    case Id::Export:
        line(p, 12, 4, 12, 15);
        polyline(p, {{7, 10}, {12, 15}, {17, 10}});
        polyline(p, {{4, 14}, {4, 20}, {20, 20}, {20, 14}});
        break;
    case Id::Atom:
        p.drawEllipse(QPointF(12, 12), 2, 2);
        for (int i = 0; i < 3; ++i) {
            p.save();
            p.translate(12, 12);
            p.rotate(i * 60);
            p.drawEllipse(QPointF(0, 0), 9.5, 3.8);
            p.restore();
        }
        break;
    case Id::Close:
        line(p, 6.5, 6.5, 17.5, 17.5);
        line(p, 17.5, 6.5, 6.5, 17.5);
        break;
    case Id::Help:
        p.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        p.drawArc(QRectF(9, 7.5, 6, 5.5), 160 * 16, -230 * 16);
        line(p, 12, 12.8, 12, 14);
        p.drawPoint(QPointF(12, 16.8));
        break;
    case Id::Search:
        p.drawEllipse(QPointF(10.5, 10.5), 5.5, 5.5);
        line(p, 14.5, 14.5, 20, 20);
        break;
    }
}

QPixmap render(Id id, const QColor& color, const QColor& accent, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 24.0, size / 24.0);
    drawGlyph(p, id, color, accent);
    return pm;
}

QPixmap shapeRender(PrimitiveKind kind, int size) {
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 64.0, size / 64.0);
    const QColor top(0x9d, 0xb8, 0xd9), left(0x5f, 0x7f, 0xa8), right(0x45, 0x62, 0x88), edge(0x1b, 0x25, 0x35);
    p.setPen(QPen(edge, 1.4, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    auto face = [&](std::initializer_list<QPointF> pts, const QColor& c) {
        p.setBrush(c);
        polygon(p, pts);
    };
    switch (kind) {
    case PrimitiveKind::Mesh:
        face({{32, 7}, {53, 19}, {32, 30}}, top);
        face({{32, 7}, {11, 19}, {32, 30}}, top);
        face({{11, 19}, {32, 30}, {18, 48}}, left);
        face({{11, 19}, {11, 44}, {18, 48}}, left);
        face({{32, 30}, {18, 48}, {46, 48}}, left);
        face({{32, 30}, {53, 19}, {46, 48}}, right);
        face({{53, 19}, {53, 44}, {46, 48}}, right);
        face({{18, 48}, {32, 57}, {46, 48}}, right);
        break;
    case PrimitiveKind::Cuboid:
        face({{32, 8}, {54, 20}, {32, 32}, {10, 20}}, top);
        face({{10, 20}, {32, 32}, {32, 58}, {10, 46}}, left);
        face({{32, 32}, {54, 20}, {54, 46}, {32, 58}}, right);
        break;
    case PrimitiveKind::Sphere:
    case PrimitiveKind::Hemisphere: {
        QRadialGradient g(QPointF(25, 22), 34);
        g.setColorAt(0, top);
        g.setColorAt(1, right);
        p.setBrush(g);
        if (kind == PrimitiveKind::Sphere) {
            p.drawEllipse(QPointF(32, 32), 24, 24);
        } else {
            p.drawChord(QRectF(8, 14, 48, 48), 0, 180 * 16);
            p.setBrush(left);
            p.drawEllipse(QPointF(32, 38), 24, 7);
        }
        break;
    }
    case PrimitiveKind::Cylinder:
    case PrimitiveKind::Tube: {
        p.setBrush(left);
        QPainterPath body;
        body.moveTo(10, 16);
        body.lineTo(10, 48);
        body.arcTo(QRectF(10, 42, 44, 14), 180, 180);
        body.lineTo(54, 16);
        body.closeSubpath();
        p.drawPath(body);
        p.setBrush(top);
        p.drawEllipse(QRectF(10, 9, 44, 14));
        if (kind == PrimitiveKind::Tube) {
            p.setBrush(QColor(0x3a, 0x3a, 0x3a));
            p.drawEllipse(QRectF(20, 12, 24, 8));
        }
        break;
    }
    case PrimitiveKind::Cone: {
        p.setBrush(left);
        QPainterPath body;
        body.moveTo(32, 6);
        body.lineTo(10, 48);
        body.arcTo(QRectF(10, 41, 44, 15), 180, 180);
        body.closeSubpath();
        p.drawPath(body);
        break;
    }
    case PrimitiveKind::TriangularPrism:
        face({{26, 55}, {56, 40}, {47, 7}, {17, 22}}, top);
        face({{8, 46}, {26, 55}, {17, 22}}, left);
        break;
    case PrimitiveKind::Pyramid:
        face({{32, 6}, {10, 42}, {32, 56}}, left);
        face({{32, 6}, {32, 56}, {56, 40}}, right);
        break;
    case PrimitiveKind::HexagonalPrism:
        face({{20, 14}, {44, 14}, {56, 22}, {44, 30}, {20, 30}, {8, 22}}, top);
        face({{8, 22}, {20, 30}, {20, 54}, {8, 46}}, left);
        face({{20, 30}, {44, 30}, {44, 54}, {20, 54}}, QColor(0x7a, 0x7a, 0x7a));
        face({{44, 30}, {56, 22}, {56, 46}, {44, 54}}, right);
        break;
    }
    return pm;
}

}

QIcon icon(Id id) {
    static QHash<int, QIcon> cache;
    if (const auto it = cache.constFind(int(id)); it != cache.constEnd()) return it.value();
    const auto& pal = theme::palette();
    QIcon ic;
    for (int size : {16, 24, 32, 48}) {
        ic.addPixmap(render(id, QColor(0xd0, 0xd0, 0xd0), pal.accent, size), QIcon::Normal, QIcon::Off);
        ic.addPixmap(render(id, QColor(0xff, 0xff, 0xff), pal.accent, size), QIcon::Active, QIcon::Off);
        ic.addPixmap(render(id, pal.textMuted.darker(160), pal.textMuted.darker(160), size), QIcon::Disabled, QIcon::Off);
        ic.addPixmap(render(id, QColor(0xff, 0xff, 0xff), QColor(0xff, 0xff, 0xff), size), QIcon::Normal, QIcon::On);
    }
    cache.insert(int(id), ic);
    return ic;
}

QPixmap shapePixmap(PrimitiveKind kind, int size) { return shapeRender(kind, size); }

QIcon shapeIcon(PrimitiveKind kind) {
    static QHash<int, QIcon> cache;
    if (const auto it = cache.constFind(int(kind)); it != cache.constEnd()) return it.value();
    QIcon ic;
    for (int size : {24, 32, 48, 64}) ic.addPixmap(shapeRender(kind, size));
    cache.insert(int(kind), ic);
    return ic;
}

QIcon appIcon() {
    QIcon ic;
    for (int size : {16, 24, 32, 48, 64, 128, 256}) {
        QPixmap pm(size, size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(size / 64.0, size / 64.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x2b, 0x2b, 0x2b));
        p.drawRoundedRect(QRectF(2, 2, 60, 60), 3, 3);
        p.setPen(QPen(QColor(0xe6, 0xe6, 0xe6), 3.2, Qt::SolidLine, Qt::SquareCap));
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 3; ++i) {
            p.save();
            p.translate(32, 32);
            p.rotate(i * 60);
            p.drawEllipse(QPointF(0, 0), 22, 8.5);
            p.restore();
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xff, 0xb7, 0x1b));
        p.drawEllipse(QPointF(32, 32), 5.5, 5.5);
        ic.addPixmap(pm);
    }
    return ic;
}

}
