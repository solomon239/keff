#include "app/PropertiesPanel.h"

#include "app/LengthUnits.h"

#include <QHBoxLayout>
#include <QPushButton>

#include "app/Icons.h"
#include "app/MotionDialog.h"
#include "model/Capabilities.h"

namespace keff {

namespace {

QString number(double v) { return QString::number(v, 'g', 5); }

}

PropertiesPanel::PropertiesPanel(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    stack_ = new QStackedWidget;
    outer->addWidget(stack_);

    auto* emptyPage = new QWidget;
    auto* el = new QVBoxLayout(emptyPage);
    el->setContentsMargins(24, 40, 24, 24);
    auto* emptyLabel = mutedLabel(QStringLiteral("No body selected. Select a body in the 3D view or in the Bodies list to edit its properties."));
    emptyLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    el->addWidget(emptyLabel);
    el->addStretch(1);
    stack_->addWidget(emptyPage);

    auto* multiPage = new QWidget;
    auto* ml = new QVBoxLayout(multiPage);
    ml->setContentsMargins(24, 40, 24, 24);
    multiLabel_ = mutedLabel({});
    multiLabel_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    ml->addWidget(multiLabel_);
    ml->addStretch(1);
    stack_->addWidget(multiPage);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    editor_ = new QWidget;
    auto* el2 = new QVBoxLayout(editor_);
    el2->setContentsMargins(0, 0, 0, 0);
    el2->setSpacing(0);
    scroll->setWidget(editor_);
    stack_->addWidget(scroll);

    auto* headHost = new QWidget;
    auto* head = new QHBoxLayout(headHost);
    head->setContentsMargins(16, 14, 16, 14);
    head->setSpacing(12);
    kindIcon_ = new QLabel;
    kindIcon_->setFixedSize(34, 34);
    kindLabel_ = new QLabel;
    kindLabel_->setProperty("muted", true);
    name_ = new QLineEdit;
    name_->setToolTip(QStringLiteral("Names are generated from the material. Enter a name to override; clear the field to restore automatic naming."));
    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(3);
    titleCol->addWidget(name_);
    titleCol->addWidget(kindLabel_);
    head->addWidget(kindIcon_);
    head->addLayout(titleCol, 1);
    el2->addWidget(headHost);

    auto* hair = new QFrame;
    hair->setFixedHeight(1);
    hair->setStyleSheet(QStringLiteral("background:#4d4d4d; border:none;"));
    el2->addWidget(hair);

    geometrySection_ = new Section(QStringLiteral("Shape Size"));
    auto* geometryHost = new QWidget;
    geometryGrid_ = new FormGrid(geometryHost);
    geometrySection_->body()->addWidget(geometryHost);
    el2->addWidget(geometrySection_);

    placementSection_ = new Section(QStringLiteral("Position and Rotation"));
    auto* placementHost = new QWidget;
    placementGrid_ = new FormGrid(placementHost);
    const char* axisNames[3] = {"X", "Y", "Z"};
    for (int i = 0; i < 3; ++i) {
        pos_[i] = makeSpin(-1e6, 1e6, 4, QStringLiteral("cm"));
        pos_[i]->setToolTip(i == 2 ? QStringLiteral("Elevation of the body base above the ground plane.")
                                   : QStringLiteral("Center of the body along this axis."));
        placementGrid_->addRow(i == 2 ? QStringLiteral("Z (height)") : QString::fromLatin1(axisNames[i]), pos_[i]);
    }
    for (int i = 0; i < 3; ++i) {
        rot_[i] = makeSpin(-36000, 36000, 3, QStringLiteral("°"));
        rot_[i]->setToolTip(QStringLiteral("Rotation about the body center."));
        placementGrid_->addRow(QStringLiteral("Rotate %1").arg(QString::fromLatin1(axisNames[i])), rot_[i]);
    }
    placementSection_->body()->addWidget(placementHost);
    el2->addWidget(placementSection_);

    materialSection_ = new Section(QStringLiteral("Material"));
    materialEditor_ = new MaterialEditor;
    materialSection_->body()->addWidget(materialEditor_);
    el2->addWidget(materialSection_);

    sourceSection_ = new Section(QStringLiteral("Source"));
    useAsSource_ = new QCheckBox(QStringLiteral("Use this body as a source"));
    useAsSource_->setToolTip(QStringLiteral("The body emits particles uniformly from its entire volume."));
    sourceSection_->body()->addWidget(useAsSource_);
    sourceEditor_ = new SourceEditor;
    sourceSection_->body()->addWidget(sourceEditor_);
    el2->addWidget(sourceSection_);

    motionSection_ = new Section(QStringLiteral("Motion"));
    motionList_ = new QListWidget;
    motionList_->setMaximumHeight(110);
    motionList_->setWordWrap(true);
    motionSection_->body()->addWidget(motionList_);
    auto* mb = new QHBoxLayout;
    addMotion_ = new QPushButton(QStringLiteral("Add Motion…"));
    addMotion_->setIcon(icons::icon(icons::Id::Motion));
    removeMotion_ = new QPushButton(QStringLiteral("Remove"));
    mb->addWidget(addMotion_, 1);
    mb->addWidget(removeMotion_);
    motionSection_->body()->addLayout(mb);
    motionHint_ = mutedLabel({});
    motionSection_->body()->addWidget(motionHint_);
    el2->addWidget(motionSection_);
    el2->addStretch(1);

    sections_ = {geometrySection_, placementSection_, materialSection_, sourceSection_, motionSection_};
    relaxMinimumSizes(editor_);

    connect(doc_, &Document::selectionChanged, this, &PropertiesPanel::refresh);
    connect(doc_, &Document::projectChanged, this, &PropertiesPanel::refresh);

    connect(name_, &QLineEdit::editingFinished, this, [this] {
        if (refreshing_ || currentId() == 0) return;
        doc_->renameBody(currentId(), name_->text());
    });
    for (int i = 0; i < 3; ++i) {
        connect(pos_[i], qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, i](double) {
            if (refreshing_ || currentId() == 0) return;
            const Vec3 v{pos_[0]->value(), pos_[1]->value(), pos_[2]->value()};
            doc_->setBodyBasePosition(currentId(), v, 1 << i);
        });
        connect(rot_[i], qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, i](double v) {
            if (refreshing_ || currentId() == 0) return;
            const int id = currentId();
            doc_->editBody(id, QStringLiteral("Rotate"), [&](Body& b, Project&) { b.transform.euler[i] = v; }, 500000 + id * 4 + i);
        });
    }
    connect(materialEditor_, &MaterialEditor::materialChanged, this, [this](const Material& m) {
        if (refreshing_ || currentId() == 0) return;
        const int id = currentId();
        doc_->editBody(id, QStringLiteral("Change material"), [&](Body& b, Project& p) {
            b.material = m;
            if (b.autoName) p.assignName(b);
        }, 600000 + id);
    });
    connect(useAsSource_, &QCheckBox::toggled, this, [this](bool on) {
        if (refreshing_ || currentId() == 0) return;
        doc_->editBody(currentId(), QStringLiteral("Toggle source"), [&](Body& b, Project&) { b.source.enabled = on; });
    });
    connect(sourceEditor_, &SourceEditor::sourceChanged, this, [this](const SourceDef& s) {
        if (refreshing_ || currentId() == 0) return;
        const int id = currentId();
        doc_->editBody(id, QStringLiteral("Edit source"), [&](Body& b, Project&) {
            const bool enabled = b.source.enabled;
            b.source = s;
            b.source.enabled = enabled;
        }, 700000 + id);
    });
    connect(addMotion_, &QPushButton::clicked, this, &PropertiesPanel::addMotion);
    connect(removeMotion_, &QPushButton::clicked, this, &PropertiesPanel::removeMotion);
    refresh();
}

int PropertiesPanel::currentId() const {
    return doc_->selection().size() == 1 ? *doc_->selection().begin() : 0;
}

void PropertiesPanel::updateSummaries(const Body& b) {
    if (b.kind == BodyKind::Primitive) {
        QStringList parts;
        const auto& specs = primitives::paramSpecs(b.primitive);
        for (std::size_t i = 0; i < specs.size(); ++i) parts << number(LengthUnits::instance().show(b.params[i]));
        if (b.primitive == PrimitiveKind::Mesh) {
            const Vec3 size = scene::localBoundsOf(b).size();
            parts.clear();
            if (b.geometry)
                for (int i = 0; i < 3; ++i) parts << number(LengthUnits::instance().show(size[i]));
        }
        geometrySection_->setSummary(parts.join(QStringLiteral(" × ")) + QStringLiteral(" ") + LengthUnits::instance().symbol());
    }
    const Vec3 base = scene::basePosition(scene::worldBounds(b, Affine{}));
    QString placement = QStringLiteral("%1, %2, %3").arg(number(LengthUnits::instance().show(base.x)), number(LengthUnits::instance().show(base.y)), number(LengthUnits::instance().show(base.z)));
    if (b.transform.euler.norm2() > 0.0) placement += QStringLiteral("  ·  rotated");
    placementSection_->setSummary(placement);
    const bool hole = b.isHoleLike();
    if (hole) materialSection_->setSummary(QStringLiteral("Hole"));
    else if (!b.material.isAssigned()) materialSection_->setSummary(QStringLiteral("Not assigned"), true);
    else materialSection_->setSummary(b.material.label());
    const bool isSourceOnly = b.kind == BodyKind::PointSource || b.kind == BodyKind::BeamSource;
    if (b.source.enabled || isSourceOnly) sourceSection_->setSummary(particleName(b.source.particle));
    else sourceSection_->setSummary(QStringLiteral("Off"));
    motionSection_->setSummary(b.motions.isEmpty() ? QStringLiteral("None") : QStringLiteral("%1 motion(s)").arg(b.motions.size()));
}

void PropertiesPanel::refresh() {
    refreshing_ = true;
    const auto& sel = doc_->selection();
    if (sel.empty()) {
        stack_->setCurrentIndex(0);
        shownId_ = 0;
        refreshing_ = false;
        return;
    }
    if (sel.size() > 1) {
        multiLabel_->setText(QStringLiteral("%1 bodies selected.\n\nGroup merges them into one body, Align aligns them and Mirror reflects them. Select a single body to edit its properties.").arg(sel.size()));
        stack_->setCurrentIndex(1);
        shownId_ = 0;
        refreshing_ = false;
        return;
    }
    const Body* b = doc_->project().find(*sel.begin());
    if (!b) {
        stack_->setCurrentIndex(0);
        refreshing_ = false;
        return;
    }
    stack_->setCurrentIndex(2);
    const Capabilities caps = Capabilities::of(doc_->project());
    const bool isLeafShape = b->kind == BodyKind::Primitive;
    const bool isSourceOnly = b->kind == BodyKind::PointSource || b->kind == BodyKind::BeamSource;

    if (!name_->hasFocus() || name_->text().isEmpty()) name_->setText(b->name);
    switch (b->kind) {
    case BodyKind::Primitive:
        kindIcon_->setPixmap(icons::shapePixmap(b->primitive, 34));
        kindLabel_->setText(primitives::kindName(b->primitive));
        break;
    case BodyKind::Group:
        kindIcon_->setPixmap(icons::icon(icons::Id::Group).pixmap(30, 30));
        kindLabel_->setText(QStringLiteral("Group of %1 shapes").arg(b->children.size()));
        break;
    case BodyKind::PointSource:
        kindIcon_->setPixmap(icons::icon(icons::Id::PointSource).pixmap(30, 30));
        kindLabel_->setText(QStringLiteral("Point source"));
        break;
    case BodyKind::BeamSource:
        kindIcon_->setPixmap(icons::icon(icons::Id::BeamSource).pixmap(30, 30));
        kindLabel_->setText(QStringLiteral("Beam source"));
        break;
    }

    geometrySection_->setVisible(isLeafShape);
    if (isLeafShape) {
        const bool rebuild = shownId_ != b->id || shownKind_ != static_cast<int>(b->primitive) || paramSpins_.isEmpty();
        if (rebuild) {
            geometryGrid_->clear();
            paramSpins_.clear();
            const auto& specs = primitives::paramSpecs(b->primitive);
            const int id = b->id;
            for (std::size_t i = 0; i < specs.size(); ++i) {
                const bool factor = b->primitive == PrimitiveKind::Mesh;
                auto* spin = factor ? makeSpin(0.0001, 1e6, 4, QString()) : makeSpin(specs[i].minimum, 1e6, 4, QStringLiteral("cm"));
                geometryGrid_->addRow(specs[i].label, spin);
                paramSpins_.append(spin);
                connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, i, id](double v) {
                    if (refreshing_) return;
                    doc_->editBody(id, QStringLiteral("Resize"), [&](Body& body, Project&) { body.params[i] = v; }, 400000 + id * 8 + int(i));
                });
            }
            relaxMinimumSizes(editor_);
        }
        for (int i = 0; i < paramSpins_.size(); ++i) paramSpins_[i]->setValue(b->params[std::size_t(i)]);
        shownKind_ = static_cast<int>(b->primitive);
    }
    shownId_ = b->id;

    const Vec3 base = scene::basePosition(scene::worldBounds(*b, Affine{}));
    for (int i = 0; i < 3; ++i) {
        pos_[i]->setValue(base[i]);
        rot_[i]->setValue(b->transform.euler[i]);
        placementGrid_->setRowVisible(rot_[i], !isSourceOnly);
    }

    materialSection_->setVisible(!isSourceOnly);
    if (!isSourceOnly) {
        materialEditor_->setHoleAllowed(isLeafShape);
        if (shownMaterialId_ != b->id || materialEditor_->material().toJson() != b->material.toJson()) materialEditor_->setMaterial(b->material);
        shownMaterialId_ = b->id;
    }

    useAsSource_->setVisible(!isSourceOnly);
    useAsSource_->setChecked(b->source.enabled);
    sourceEditor_->setVisible(b->source.enabled || isSourceOnly);
    sourceEditor_->setSource(b->source, b->kind, caps);
    useAsSource_->setEnabled(!b->isHoleLike());

    motionList_->clear();
    for (const Motion& m : b->motions) {
        QString text;
        if (m.kind == MotionKind::Translate)
            text = QStringLiteral("Translate by (%1, %2, %3) %4").arg(number(LengthUnits::instance().show(m.delta.x)), number(LengthUnits::instance().show(m.delta.y)), number(LengthUnits::instance().show(m.delta.z)), LengthUnits::instance().symbol());
        else
            text = QStringLiteral("Rotate %1° about axis (%2, %3, %4)").arg(number(m.angle), number(m.axis.x), number(m.axis.y), number(m.axis.z));
        text += QStringLiteral("  ·  %1 s → %2 s").arg(number(m.startTime), number(m.endTime));
        motionList_->addItem(text);
    }
    addMotion_->setEnabled(caps.motion);
    removeMotion_->setEnabled(caps.motion && !b->motions.isEmpty());
    addMotion_->setToolTip(caps.motion ? QStringLiteral("Define a motion for this body during the simulation.") : motionUnavailableReason());
    motionHint_->setText(caps.motion ? QString() : motionUnavailableReason());
    motionHint_->setVisible(!caps.motion);
    updateSummaries(*b);
    refreshing_ = false;
}

void PropertiesPanel::addMotion() {
    const int id = currentId();
    const Body* b = doc_->project().find(id);
    if (!b) return;
    const Aabb box = scene::worldBounds(*b, Affine{});
    const Project& p = doc_->project();
    MotionDialog dialog(scene::basePosition(box), box.center(), p.settings.startTime, p.settings.endTime, this);
    if (dialog.exec() != QDialog::Accepted) return;
    const Motion m = dialog.motion();
    doc_->editBody(id, QStringLiteral("Add motion"), [&](Body& body, Project&) { body.motions.append(m); });
}

void PropertiesPanel::removeMotion() {
    const int id = currentId();
    const int row = motionList_->currentRow();
    if (id == 0 || row < 0) return;
    doc_->editBody(id, QStringLiteral("Remove motion"), [&](Body& body, Project&) {
        if (row < body.motions.size()) body.motions.removeAt(row);
    });
}

}
