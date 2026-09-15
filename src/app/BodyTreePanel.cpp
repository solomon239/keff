#include "app/BodyTreePanel.h"

#include <QHeaderView>
#include <QPainter>
#include <functional>

#include "app/Icons.h"
#include "app/Theme.h"

namespace keff {

BodyTreePanel::BodyTreePanel(Document* doc, QWidget* parent) : QTreeWidget(parent), doc_(doc) {
    setColumnCount(2);
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(0);
    setAllColumnsShowFocus(true);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setIconSize(QSize(20, 20));
    setFrameShape(QFrame::NoFrame);
    setStyleSheet(QStringLiteral("QTreeWidget { border: none; background: transparent; padding: 2px; } QTreeWidget::item { height: 26px; }"));
    setUniformRowHeights(true);
    setContextMenuPolicy(Qt::CustomContextMenu);
    header()->setStretchLastSection(false);
    header()->setSectionResizeMode(0, QHeaderView::Stretch);
    header()->setSectionResizeMode(1, QHeaderView::Fixed);
    header()->resizeSection(1, 30);
    setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::DoubleClicked);

    connect(doc_, &Document::projectChanged, this, &BodyTreePanel::rebuild);
    connect(doc_, &Document::selectionChanged, this, &BodyTreePanel::syncSelection);
    connect(this, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (updating_) return;
        std::set<int> ids;
        for (QTreeWidgetItem* item : selectedItems()) ids.insert(item->data(0, Qt::UserRole).toInt());
        updating_ = true;
        doc_->setSelection(ids);
        updating_ = false;
    });
    connect(this, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
        if (updating_ || column != 0) return;
        doc_->renameBody(item->data(0, Qt::UserRole).toInt(), item->text(0));
    });
    connect(this, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int column) {
        if (column != 1) return;
        const int id = item->data(0, Qt::UserRole).toInt();
        doc_->editBody(id, QStringLiteral("Toggle visibility"), [](Body& b, Project&) { b.visible = !b.visible; });
    });
    connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        if (QTreeWidgetItem* item = itemAt(pos); item && !item->isSelected()) {
            clearSelection();
            item->setSelected(true);
        }
        emit contextMenuRequested(viewport()->mapToGlobal(pos));
    });
    rebuild();
}

void BodyTreePanel::rebuild() {
    const Project& p = doc_->project();
    size_t sig = std::hash<size_t>()(p.bodies.size());
    auto mix = [&sig](size_t v) { sig ^= v + 0x9e3779b97f4a7c15ULL + (sig << 6) + (sig >> 2); };
    for (const Body& b : p.bodies) {
        mix(size_t(b.id));
        mix(qHash(b.name));
        mix(size_t(b.kind));
        mix(size_t(b.primitive));
        mix(size_t(b.visible));
        mix(size_t(b.children.size()));
        mix(size_t(b.motions.size()));
        mix(size_t(b.source.enabled));
        mix(size_t(b.isHoleLike()));
    }
    if (built_ && sig == signature_) return;
    built_ = true;
    signature_ = sig;
    updating_ = true;
    clear();
    for (const Body& b : p.bodies) {
        auto* item = new QTreeWidgetItem(this);
        item->setText(0, b.name);
        item->setData(0, Qt::UserRole, b.id);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        QIcon icon;
        QString tip;
        switch (b.kind) {
        case BodyKind::Primitive:
            icon = icons::shapeIcon(b.primitive);
            tip = primitives::kindName(b.primitive);
            break;
        case BodyKind::Group:
            icon = icons::icon(icons::Id::Group);
            tip = QStringLiteral("Group of %1 shapes").arg(b.children.size());
            break;
        case BodyKind::PointSource:
            icon = icons::icon(icons::Id::PointSource);
            tip = QStringLiteral("Point source");
            break;
        case BodyKind::BeamSource:
            icon = icons::icon(icons::Id::BeamSource);
            tip = QStringLiteral("Beam source");
            break;
        }
        if (b.source.enabled && b.isSolidCapable()) tip += QStringLiteral(" · source");
        if (!b.motions.isEmpty()) tip += QStringLiteral(" · %1 motion(s)").arg(b.motions.size());
        if (b.isHoleLike()) tip += QStringLiteral(" · hole");
        item->setIcon(0, icon);
        item->setToolTip(0, tip);
        item->setIcon(1, icons::icon(b.visible ? icons::Id::Eye : icons::Id::EyeOff));
        item->setToolTip(1, b.visible ? QStringLiteral("Hide in the 3D view") : QStringLiteral("Show in the 3D view"));
        if (b.isHoleLike()) item->setForeground(0, theme::palette().danger.lighter(130));
        else if (!b.visible) item->setForeground(0, theme::palette().textMuted);
    }
    updating_ = false;
    emit countChanged(int(p.bodies.size()));
    syncSelection();
}

void BodyTreePanel::paintEvent(QPaintEvent* e) {
    QTreeWidget::paintEvent(e);
    if (topLevelItemCount() > 0) return;
    QPainter p(viewport());
    p.setPen(theme::palette().textMuted);
    p.drawText(viewport()->rect().adjusted(18, 0, -18, 0), Qt::AlignCenter | Qt::TextWordWrap,
               QStringLiteral("No bodies defined.\nAdd a shape from the Shapes panel."));
}

void BodyTreePanel::syncSelection() {
    if (updating_) return;
    updating_ = true;
    clearSelection();
    for (int i = 0; i < topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = topLevelItem(i);
        item->setSelected(doc_->selection().count(item->data(0, Qt::UserRole).toInt()) > 0);
    }
    updating_ = false;
}

}
