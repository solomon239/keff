#include "app/ShapeLibraryPanel.h"

#include <QApplication>
#include <QDrag>
#include <QGridLayout>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>

#include "app/Icons.h"
#include "app/Widgets.h"

namespace keff {

ShapeButton::ShapeButton(const QString& payload, const QString& label, const QIcon& icon, QWidget* parent)
    : QToolButton(parent), payload_(payload) {
    setProperty("shapeButton", true);
    setText(label);
    setIcon(icon);
    setIconSize(QSize(28, 28));
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    setFixedHeight(68);
    setMinimumWidth(70);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    QFont f = font();
    f.setPointSizeF(8.5);
    setFont(f);
    setToolTip(QStringLiteral("Add %1 (select, or drag into the 3D view)").arg(label.toLower()));
}

void ShapeButton::mousePressEvent(QMouseEvent* e) {
    pressPos_ = e->pos();
    QToolButton::mousePressEvent(e);
}

void ShapeButton::mouseMoveEvent(QMouseEvent* e) {
    if (!(e->buttons() & Qt::LeftButton) || (e->pos() - pressPos_).manhattanLength() < QApplication::startDragDistance()) {
        QToolButton::mouseMoveEvent(e);
        return;
    }
    auto* mime = new QMimeData;
    mime->setData(QStringLiteral("application/x-keff-shape"), payload_.toUtf8());
    auto* drag = new QDrag(this);
    drag->setMimeData(mime);
    drag->setPixmap(icon().pixmap(48, 48));
    drag->setHotSpot(QPoint(24, 24));
    setDown(false);
    drag->exec(Qt::CopyAction);
}

ShapeLibraryPanel::ShapeLibraryPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 16);
    layout->setSpacing(10);

    auto heading = [](const QString& text) {
        auto* l = new QLabel(text);
        l->setProperty("muted", true);
        QFont f = l->font();
        f.setPointSizeF(8.5);
        f.setBold(true);
        l->setFont(f);
        return l;
    };

    layout->addWidget(heading(QStringLiteral("Basic shapes")));
    auto* grid = new QGridLayout;
    grid->setSpacing(8);
    for (int c = 0; c < 3; ++c) grid->setColumnStretch(c, 1);
    for (int i = 0; i < kPrimitiveKindCount; ++i) {
        const auto kind = static_cast<PrimitiveKind>(i);
        QString label = primitives::kindName(kind);
        label.replace(QStringLiteral("Triangular prism"), QStringLiteral("Tri. prism")).replace(QStringLiteral("Hexagonal prism"), QStringLiteral("Hex. prism"));
        auto* b = new ShapeButton(QStringLiteral("primitive:") + primitives::kindKey(kind), label, icons::shapeIcon(kind), this);
        connect(b, &QToolButton::clicked, this, [this, kind] { emit addRequested(QStringLiteral("primitive:") + primitives::kindKey(kind)); });
        grid->addWidget(b, i / 3, i % 3);
    }
    layout->addLayout(grid);

    layout->addSpacing(4);
    layout->addWidget(heading(QStringLiteral("Sources without a shape")));
    auto* sources = new QGridLayout;
    sources->setSpacing(8);
    for (int c = 0; c < 3; ++c) sources->setColumnStretch(c, 1);
    auto* point = new ShapeButton(QStringLiteral("source:point"), QStringLiteral("Point source"), icons::icon(icons::Id::PointSource), this);
    auto* beam = new ShapeButton(QStringLiteral("source:beam"), QStringLiteral("Beam source"), icons::icon(icons::Id::BeamSource), this);
    point->setToolTip(QStringLiteral("Emits particles from a single point"));
    beam->setToolTip(QStringLiteral("Emits particles along an axis"));
    connect(point, &QToolButton::clicked, this, [this] { emit addRequested(QStringLiteral("source:point")); });
    connect(beam, &QToolButton::clicked, this, [this] { emit addRequested(QStringLiteral("source:beam")); });
    sources->addWidget(point, 0, 0);
    sources->addWidget(beam, 0, 1);
    layout->addLayout(sources);

    layout->addStretch(1);
}

}
