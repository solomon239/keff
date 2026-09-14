#include "app/Widgets.h"

#include "app/LengthUnits.h"

#include <QAbstractSpinBox>
#include <QComboBox>
#include <QDoubleValidator>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QAbstractTextDocumentLayout>
#include <QPainter>
#include <QTextDocument>
#include <cmath>
#include <QStyle>

namespace keff {

SciEdit::SciEdit(QWidget* parent) : QLineEdit(parent) {
    auto* v = new QDoubleValidator(-1e300, 1e300, 12, this);
    v->setNotation(QDoubleValidator::ScientificNotation);
    setValidator(v);
    connect(this, &QLineEdit::editingFinished, this, [this] { emit valueEdited(value()); });
}

void SciEdit::setValue(double v) { setText(QString::number(v, 'g', 8)); }

PanelHeader::PanelHeader(const QString& title, QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("panelHeader"));
    setFixedHeight(30);
    layout_ = new QHBoxLayout(this);
    layout_->setContentsMargins(12, 0, 8, 0);
    layout_->setSpacing(8);
    auto* label = new QLabel(title);
    label->setObjectName(QStringLiteral("panelTitle"));
    layout_->addWidget(label);
    layout_->addStretch(1);
    badge_ = new QLabel;
    badge_->setObjectName(QStringLiteral("panelBadge"));
    badge_->hide();
    layout_->addWidget(badge_);
}

void PanelHeader::setBadge(const QString& text) {
    badge_->setText(text);
    badge_->setVisible(!text.isEmpty());
}

void PanelHeader::addTrailing(QWidget* widget) { layout_->addWidget(widget); }

ElidedLabel::ElidedLabel(QWidget* parent) : QLabel(parent) {
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setMinimumWidth(0);
    setAlignment(Qt::AlignRight | Qt::AlignVCenter);
}

void ElidedLabel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setPen(palette().color(foregroundRole()));
    p.setFont(font());
    p.drawText(rect(), int(alignment()), fontMetrics().elidedText(text(), Qt::ElideRight, width()));
}

SectionHeader::SectionHeader(const QString& title, bool nested, QWidget* parent) : QFrame(parent) {
    setObjectName(nested ? QStringLiteral("sectionHeaderNested") : QStringLiteral("sectionHeader"));
    setFixedHeight(nested ? 28 : 32);
    setCursor(Qt::PointingHandCursor);
    auto* l = new QHBoxLayout(this);
    l->setContentsMargins(nested ? 4 : 10, 0, nested ? 4 : 10, 0);
    l->setSpacing(8);
    chevron_ = new QLabel(QStringLiteral("\u25B6"));
    chevron_->setObjectName(QStringLiteral("sectionChevron"));
    chevron_->setFixedWidth(12);
    { QFont f = chevron_->font(); f.setPointSizeF(6.5); chevron_->setFont(f); }
    title_ = new QLabel(title);
    title_->setObjectName(QStringLiteral("sectionTitle"));
    summary_ = new ElidedLabel;
    summary_->setObjectName(QStringLiteral("sectionSummary"));
    l->addWidget(chevron_);
    l->addWidget(title_);
    l->addWidget(summary_, 1);
    for (QLabel* label : {chevron_, title_}) label->setAttribute(Qt::WA_TransparentForMouseEvents);
    summary_->setAttribute(Qt::WA_TransparentForMouseEvents);
}

void SectionHeader::setExpanded(bool expanded) {
    chevron_->setText(expanded ? QStringLiteral("\u25BC") : QStringLiteral("\u25B6"));
    summary_->setVisible(!expanded);
}

void SectionHeader::setSummary(const QString& text, bool warn) {
    summary_->setText(text);
    summary_->setProperty("warn", warn);
    summary_->style()->unpolish(summary_);
    summary_->style()->polish(summary_);
}

void SectionHeader::setTitle(const QString& title) { title_->setText(title); }

void SectionHeader::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && rect().contains(e->pos())) emit clicked();
    QFrame::mouseReleaseEvent(e);
}

Section::Section(const QString& title, QWidget* parent, bool nested) : QFrame(parent) {
    setProperty(nested ? "sectionNested" : "section", true);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    header_ = new SectionHeader(title, nested);
    outer->addWidget(header_);
    content_ = new QWidget;
    content_->setObjectName(QStringLiteral("sectionContent"));
    body_ = new QVBoxLayout(content_);
    body_->setContentsMargins(nested ? 4 : 12, 4, nested ? 4 : 12, nested ? 8 : 12);
    body_->setSpacing(8);
    outer->addWidget(content_);
    connect(header_, &SectionHeader::clicked, this, [this] { setExpanded(!expanded_); });
    setExpanded(false);
}

void Section::setExpanded(bool expanded) {
    expanded_ = expanded;
    content_->setVisible(expanded);
    header_->setExpanded(expanded);
    emit toggled(expanded);
}

void Section::setSummary(const QString& text, bool warn) { header_->setSummary(text, warn); }

void Section::setCard(bool card) {
    setProperty("sectionCard", card);
    style()->unpolish(this);
    style()->polish(this);
}

FormGrid::FormGrid(QWidget* parent) : QGridLayout(parent) {
    setContentsMargins(0, 0, 0, 0);
    setHorizontalSpacing(12);
    setVerticalSpacing(9);
    setColumnStretch(0, 2);
    setColumnStretch(1, 3);
    setColumnMinimumWidth(0, 0);
    setColumnMinimumWidth(1, 0);
}

QLabel* FormGrid::addRow(const QString& text, QWidget* field) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setProperty("muted", true);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    label->setMinimumWidth(0);
    addWidget(label, next_, 0, Qt::AlignVCenter);
    field->setSizePolicy(QSizePolicy::Ignored, field->sizePolicy().verticalPolicy());
    addWidget(field, next_, 1);
    rows_.append({label, field});
    ++next_;
    return label;
}

QLabel* FormGrid::addWide(const QString& text, QWidget* field) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    label->setProperty("muted", true);
    label->setMinimumWidth(0);
    addWidget(label, next_, 0, 1, 2);
    ++next_;
    addWidget(field, next_, 0, 1, 2);
    ++next_;
    rows_.append({label, field});
    return label;
}

void FormGrid::addFull(QWidget* widget) {
    addWidget(widget, next_, 0, 1, 2);
    ++next_;
}

void FormGrid::setRowVisible(QWidget* field, bool visible) {
    for (const Row& r : rows_) {
        if (r.field != field) continue;
        r.label->setVisible(visible);
        r.field->setVisible(visible);
    }
}

void FormGrid::clear() {
    for (const Row& r : rows_) {
        removeWidget(r.label);
        removeWidget(r.field);
        delete r.label;
        delete r.field;
    }
    rows_.clear();
    next_ = 0;
}

AutoText::AutoText(QWidget* parent) : QTextBrowser(parent) {
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setOpenLinks(false);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    setMinimumWidth(0);
    document()->setDocumentMargin(0);
    viewport()->setAutoFillBackground(false);
    setStyleSheet(QStringLiteral("QTextBrowser { background: transparent; border: none; }"));
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this] { fit(); });
}

void AutoText::fit() {
    const int w = std::max(10, viewport()->width());
    if (std::abs(document()->textWidth() - w) > 0.5) document()->setTextWidth(w);
    const int h = static_cast<int>(std::ceil(document()->size().height())) + 4;
    if (h != height()) {
        setFixedHeight(h);
        updateGeometry();
    }
}

void AutoText::resizeEvent(QResizeEvent* e) {
    QTextBrowser::resizeEvent(e);
    fit();
}

void AutoText::setHtml(const QString& html) {
    QTextBrowser::setHtml(html);
    fit();
}

QWidget* centeredColumn(QWidget* content, int maxWidth) {
    content->setMaximumWidth(maxWidth);
    auto* wrapper = new QWidget;
    auto* l = new QHBoxLayout(wrapper);
    l->setContentsMargins(0, 0, 0, 0);
    l->addStretch(1);
    l->addWidget(content, 100);
    l->addStretch(1);
    return wrapper;
}

QWidget* evenRow(const QList<QWidget*>& widgets, int spacing) {
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(spacing);
    for (QWidget* x : widgets) {
        if (qobject_cast<QLabel*>(x)) {
            l->addWidget(x, 0);
        } else {
            x->setSizePolicy(QSizePolicy::Ignored, x->sizePolicy().verticalPolicy());
            l->addWidget(x, 1);
        }
    }
    return w;
}

void relaxMinimumSizes(QWidget* root) {
    const auto spins = root->findChildren<QAbstractSpinBox*>();
    for (QAbstractSpinBox* s : spins) s->setMinimumWidth(44);
    const auto combos = root->findChildren<QComboBox*>();
    for (QComboBox* c : combos) {
        c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        c->setMinimumContentsLength(6);
        c->setMinimumWidth(44);
    }
    const auto edits = root->findChildren<QLineEdit*>();
    for (QLineEdit* e : edits)
        if (!qobject_cast<QAbstractSpinBox*>(e->parentWidget())) e->setMinimumWidth(40);
}

QSpinBox* makeIntSpin(int minimum, int maximum) {
    auto* s = new QSpinBox;
    s->setRange(minimum, maximum);
    s->setKeyboardTracking(false);
    s->setAlignment(Qt::AlignRight);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    s->setMinimumWidth(44);
    return s;
}

QDoubleSpinBox* makeSpin(double minimum, double maximum, int decimals, const QString& suffix, double step) {
    const bool length = suffix == QLatin1String("cm");
    QDoubleSpinBox* s = length ? new LengthSpinBox : new QDoubleSpinBox;
    s->setRange(minimum, maximum);
    s->setDecimals(decimals);
    s->setSingleStep(step);
    s->setKeyboardTracking(false);
    s->setGroupSeparatorShown(false);
    if (!suffix.isEmpty() && !length) s->setSuffix(QStringLiteral(" ") + suffix);
    s->setAlignment(Qt::AlignRight);
    s->setButtonSymbols(QAbstractSpinBox::NoButtons);
    s->setMinimumWidth(44);
    return s;
}

QLabel* mutedLabel(const QString& text, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setProperty("muted", true);
    l->setWordWrap(true);
    return l;
}

QLabel* headingLabel(const QString& text, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setProperty("heading", true);
    return l;
}

void setReason(QWidget* widget, bool enabled, const QString& reasonWhenDisabled, const QString& tooltipWhenEnabled) {
    widget->setEnabled(enabled);
    widget->setToolTip(enabled ? tooltipWhenEnabled : reasonWhenDisabled);
}

}
