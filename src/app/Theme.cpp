#include "app/Theme.h"

#include <QApplication>
#include <functional>
#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QStandardPaths>
#include <QStyleFactory>

namespace keff::theme {

const Palette& palette() {
    static const Palette p;
    return p;
}

QStringList fontFamilies() {
    return {QStringLiteral("Segoe UI"), QStringLiteral("Open Sans"), QStringLiteral("Noto Sans"), QStringLiteral("DejaVu Sans")};
}

QString fontFamily() {
    const QStringList available = QFontDatabase::families();
    for (const QString& f : fontFamilies())
        if (available.contains(f)) return f;
    return QApplication::font().family();
}

namespace {

QString writeGlyph(const QString& name, const std::function<void(QPainter&)>& draw, int size = 16) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/keff_theme");
    QDir().mkpath(dir);
    const QString path = dir + QLatin1Char('/') + name + QStringLiteral(".png");
    QPixmap pm(size * 2, size * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2.0, 2.0);
    draw(p);
    p.end();
    pm.save(path, "PNG");
    return path;
}

}

void apply(QApplication& app) {
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    const Palette& p = palette();
    QPalette pal;
    pal.setColor(QPalette::Window, p.window);
    pal.setColor(QPalette::WindowText, p.text);
    pal.setColor(QPalette::Base, p.field);
    pal.setColor(QPalette::AlternateBase, p.panel);
    pal.setColor(QPalette::Text, p.text);
    pal.setColor(QPalette::Button, p.panelRaised);
    pal.setColor(QPalette::ButtonText, p.text);
    pal.setColor(QPalette::ToolTipBase, p.panelRaised);
    pal.setColor(QPalette::ToolTipText, p.text);
    pal.setColor(QPalette::Highlight, p.accent);
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::PlaceholderText, p.textMuted);
    pal.setColor(QPalette::Link, p.accent.lighter(130));
    pal.setColor(QPalette::Disabled, QPalette::Text, p.textMuted.darker(135));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, p.textMuted.darker(135));
    pal.setColor(QPalette::Disabled, QPalette::WindowText, p.textMuted.darker(135));
    app.setPalette(pal);
    QFont font = app.font();
    font.setFamilies(fontFamilies());
    font.setPointSizeF(9.0);
    font.setWeight(QFont::Normal);
    font.setStyleStrategy(QFont::PreferAntialias);
    app.setFont(font);
    app.setStyleSheet(styleSheet());
}

QString styleSheet() {
    const Palette& p = palette();
    auto c = [](const QColor& color) { return color.name(); };
    const QString hover = p.panelRaised.lighter(120).name();
    const QString accentDark = p.accentSoft.darker(130).name();
    const QString check = writeGlyph(QStringLiteral("check"), [](QPainter& g) {
        g.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        g.drawPolyline(QPolygonF({QPointF(3.5, 8.5), QPointF(6.5, 11.5), QPointF(12.5, 4.5)}));
    });
    const QString radio = writeGlyph(QStringLiteral("radio"), [](QPainter& g) {
        g.setPen(Qt::NoPen);
        g.setBrush(Qt::white);
        g.drawEllipse(QPointF(8, 8), 3.0, 3.0);
    });
    const QColor arrowColor = p.textMuted;
    const QString down = writeGlyph(QStringLiteral("arrow_down"), [arrowColor](QPainter& g) {
        g.setPen(Qt::NoPen);
        g.setBrush(arrowColor);
        g.drawPolygon(QPolygonF({QPointF(4, 6), QPointF(12, 6), QPointF(8, 10.5)}));
    });
    const QString right = writeGlyph(QStringLiteral("arrow_right"), [arrowColor](QPainter& g) {
        g.setPen(Qt::NoPen);
        g.setBrush(arrowColor);
        g.drawPolygon(QPolygonF({QPointF(6, 4), QPointF(6, 12), QPointF(10.5, 8)}));
    });
    QString css = QStringLiteral(R"(
* { outline: none; font-family: "Segoe UI", "Open Sans", "Noto Sans", "DejaVu Sans"; }
QToolTip { background: @RAISED@; color: @TEXT@; border: 1px solid @BORDER@; padding: 4px 6px; }
QMainWindow, QDialog { background: @WINDOW@; }
QMainWindow::separator { background: @WINDOW@; width: 4px; height: 4px; }
QMenuBar { background: @PANEL@; border-bottom: 1px solid @BORDER@; padding: 0; spacing: 0; }
QMenuBar::item { padding: 6px 10px; background: transparent; }
QMenuBar::item:selected { background: @HOVER@; }
QMenu { background: @PANEL@; border: 1px solid @BORDER@; padding: 2px 0; }
QMenu::item { padding: 5px 28px 5px 26px; }
QMenu::item:selected { background: @ACCENT@; color: white; }
QMenu::item:disabled { color: @MUTED@; background: transparent; }
QMenu::separator { height: 1px; background: @BORDER@; margin: 3px 0; }
QToolBar { background: @PANEL@; border: none; border-bottom: 1px solid @BORDER@; spacing: 2px; padding: 2px 8px; }
QToolBar::separator { background: @BORDER@; width: 1px; margin: 4px 6px; }
QToolButton { background: transparent; border: 1px solid transparent; border-radius: 2px; padding: 4px 6px; color: @TEXT@; }
QToolButton:hover { background: @HOVER@; border-color: @BORDER@; }
QToolButton:pressed { background: @ACCENTSOFT@; }
QToolButton:checked { background: @ACCENTSOFT@; border-color: @ACCENT@; }
QToolButton:disabled { color: @MUTED@; }
QToolButton::menu-indicator { image: none; }
QDockWidget { background: @PANEL@; }
QTabWidget::pane { border: none; background: @WINDOW@; }
QTabBar { background: @WINDOW@; qproperty-drawBase: 0; }
QTabBar::tab { background: @WINDOW@; color: @MUTED@; padding: 0 8px 0 14px; border: none; border-top: 2px solid transparent; border-right: 1px solid @BORDER@; height: 28px; min-width: 110px; max-width: 260px; }
QTabBar::tab:selected { color: @TEXT@; background: @PANEL@; border-top: 2px solid @GOLD@; }
QTabBar::tab:hover:!selected { color: @TEXT@; background: @PANEL@; }
QTabBar QToolButton { padding: 2px; }
QPushButton { background: @RAISED@; border: 1px solid @BORDERHI@; border-radius: 2px; padding: 4px 14px; min-height: 18px; color: @TEXT@; }
QPushButton:hover { background: @HOVER@; border-color: @MUTED@; }
QPushButton:pressed { background: @ACCENTSOFT@; }
QPushButton:disabled { color: @MUTED@; background: @PANEL@; border-color: @BORDER@; }
QPushButton:default, QPushButton[primary="true"] { background: @ACCENT@; border-color: @ACCENT@; color: white; }
QPushButton[primary="true"]:hover { background: @ACCENTHI@; border-color: @ACCENTHI@; }
QPushButton[primary="true"]:disabled { background: @ACCENTSOFT@; color: @MUTED@; border-color: @ACCENTSOFT@; }
QPushButton:checked { background: @ACCENTSOFT@; border-color: @ACCENT@; }
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit { background: @FIELD@; border: 1px solid @BORDERHI@; border-radius: 2px; padding: 2px 6px; selection-background-color: @ACCENT@; min-height: 20px; }
QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover { border-color: @MUTED@; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: @ACCENT@; }
QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled { color: @MUTED@; background: @PANEL@; border-color: @BORDER@; }
QComboBox { padding-right: 22px; }
QComboBox QAbstractItemView { background: @PANEL@; border: 1px solid @BORDERHI@; selection-background-color: @ACCENT@; selection-color: white; outline: none; padding: 0; }
QComboBox::drop-down { border: none; border-left: 1px solid @BORDER@; width: 20px; }
QComboBox::down-arrow { image: url(@DOWN@); width: 16px; height: 16px; }
QCheckBox, QRadioButton { spacing: 7px; background: transparent; }
QCheckBox::indicator, QRadioButton::indicator { width: 14px; height: 14px; background: @FIELD@; border: 1px solid @BORDERHI@; }
QCheckBox::indicator { border-radius: 2px; }
QRadioButton::indicator { border-radius: 8px; }
QCheckBox::indicator:hover, QRadioButton::indicator:hover { border-color: @ACCENT@; }
QCheckBox::indicator:checked { background: @ACCENT@; border-color: @ACCENT@; image: url(@CHECK@); }
QRadioButton::indicator:checked { background: @ACCENT@; border-color: @ACCENT@; image: url(@RADIO@); }
QCheckBox::indicator:disabled, QRadioButton::indicator:disabled { background: @PANEL@; border-color: @BORDER@; }
QCheckBox::indicator:checked:disabled, QRadioButton::indicator:checked:disabled { background: @ACCENTSOFT@; border-color: @ACCENTSOFT@; }
QAbstractItemView { background: @FIELD@; alternate-background-color: @PANEL@; border: 1px solid @BORDER@; selection-background-color: @ACCENTSOFT@; selection-color: @TEXT@; gridline-color: @BORDER@; }
QTreeView::item, QListView::item, QTableView::item { padding: 3px 4px; }
QTreeView::item:selected, QListView::item:selected, QTableView::item:selected { background: @ACCENTSOFT@; color: @TEXT@; }
QTreeView::item:hover:!selected, QListView::item:hover:!selected { background: @HOVER@; }
QHeaderView::section { background: @PANEL@; color: @TEXT@; border: none; border-right: 1px solid @BORDER@; border-bottom: 1px solid @BORDER@; padding: 4px 8px; font-weight: 600; }
QTableCornerButton::section { background: @PANEL@; border: none; }
QScrollArea { border: none; background: transparent; }
QScrollBar:vertical { background: @WINDOW@; width: 12px; margin: 0; }
QScrollBar::handle:vertical { background: #5f5f5f; min-height: 28px; margin: 2px; }
QScrollBar::handle:vertical:hover { background: #7a7a7a; }
QScrollBar:horizontal { background: @WINDOW@; height: 12px; margin: 0; }
QScrollBar::handle:horizontal { background: #5f5f5f; min-width: 28px; margin: 2px; }
QScrollBar::handle:horizontal:hover { background: #7a7a7a; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QProgressBar { background: @FIELD@; border: 1px solid @BORDERHI@; border-radius: 2px; text-align: center; color: @TEXT@; min-height: 16px; }
QProgressBar::chunk { background: @ACCENT@; }
QSlider::groove:horizontal { height: 4px; background: @BORDERHI@; }
QSlider::sub-page:horizontal { background: @ACCENT@; }
QSlider::handle:horizontal { background: @TEXT@; width: 10px; height: 16px; margin: -6px 0; border-radius: 2px; }
QGroupBox { border: 1px solid @BORDER@; border-radius: 2px; margin-top: 14px; padding: 14px 10px 10px 10px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: @TEXT@; font-weight: 600; }
QStatusBar { background: @PANEL@; border-top: 1px solid @BORDER@; color: @MUTED@; }
QStatusBar::item { border: none; }
QStatusBar QLabel { padding: 0 4px; }
QSplitter::handle { background: @WINDOW@; }
QSplitter::handle:vertical { height: 4px; }
QTextBrowser { background: @FIELD@; border: 1px solid @BORDER@; }
QLabel[muted="true"] { color: @MUTED@; }
QLabel[heading="true"] { font-size: 13pt; font-weight: 600; }
QLabel[subheading="true"] { font-size: 10pt; font-weight: 600; }
QFrame[card="true"] { background: @PANEL@; border: 1px solid @BORDER@; border-radius: 2px; }
QFrame[card="true"][selected="true"] { border: 2px solid @ACCENT@; background: @ACCENTDARK@; }
QFrame[section="true"] { background: transparent; border: none; border-bottom: 1px solid @BORDER@; border-radius: 0; }
QFrame[sectionNested="true"] { background: transparent; border: none; border-top: 1px solid @BORDER@; border-radius: 0; }
QFrame[sectionCard="true"] { background: @PANEL@; border: 1px solid @BORDER@; border-radius: 2px; }
QWidget#sectionContent { background: transparent; }
QFrame#sectionHeader, QFrame#sectionHeaderNested { background: transparent; border: none; border-radius: 0; }
QFrame#sectionHeader:hover, QFrame#sectionHeaderNested:hover { background: @HOVER@; }
QLabel#sectionTitle { font-weight: 600; background: transparent; }
QFrame#sectionHeaderNested QLabel#sectionTitle { font-weight: 600; color: @TEXT@; }
QLabel#sectionChevron { color: @MUTED@; background: transparent; }
QLabel#sectionSummary { color: @MUTED@; background: transparent; }
QLabel#sectionSummary[warn="true"] { color: @WARN@; }
QFrame#panelHeader { background: @RAISED@; border: none; border-bottom: 1px solid @BORDER@; }
QLabel#panelTitle { color: @TEXT@; font-weight: 600; background: transparent; }
QLabel#panelBadge { color: @TEXT@; background: @BORDER@; border-radius: 2px; padding: 0 6px; }
QFrame#panelBody, QFrame#panel_left, QFrame#panel_props { background: @PANEL@; border: none; }
QFrame#stepBar { background: @PANEL@; border: none; border-bottom: 1px solid @BORDER@; }
QFrame#viewBar { background: @PANEL@; border: none; border-bottom: 1px solid @BORDER@; }
#playBar { background: @PANEL@; border: none; border-top: 1px solid @BORDER@; }
QLabel#modePill { background: transparent; color: @MUTED@; border: 1px solid @BORDER@; border-radius: 2px; padding: 2px 10px; }
QPushButton[stepButton="true"] { background: transparent; border: none; border-bottom: 2px solid transparent; border-radius: 0; padding: 0 18px; height: 32px; color: @MUTED@; }
QPushButton[stepButton="true"]:hover { color: @TEXT@; background: @HOVER@; }
QPushButton[stepButton="true"]:checked { color: @TEXT@; background: transparent; border-bottom: 2px solid @GOLD@; }
QToolButton[shapeButton="true"] { background: @FIELD@; border: 1px solid @BORDER@; border-radius: 2px; padding: 4px; color: @TEXT@; }
QToolButton[shapeButton="true"]:hover { border-color: @ACCENT@; background: @HOVER@; }
QToolButton[shapeButton="true"]:pressed { background: @ACCENTSOFT@; }
QFrame#tutorialPanel { background: @PANEL@; border-left: 1px solid @BORDER@; }
QLabel#tutorialTitle { font-size: 11pt; font-weight: 600; }
QLabel#tutorialStepTitle { font-size: 10pt; font-weight: 600; }
QLabel#statCaption { color: @MUTED@; font-weight: 600; }
QLabel#statValue { font-size: 13pt; font-weight: 600; }
)");
    const QPair<QString, QString> map[] = {
        {QStringLiteral("@RAISED@"), c(p.panelRaised)}, {QStringLiteral("@TEXT@"), c(p.text)},         {QStringLiteral("@BORDERHI@"), QStringLiteral("#666666")},
        {QStringLiteral("@BORDER@"), c(p.border)},      {QStringLiteral("@WINDOW@"), c(p.window)},     {QStringLiteral("@PANEL@"), c(p.panel)},
        {QStringLiteral("@HOVER@"), hover},             {QStringLiteral("@ACCENTSOFT@"), c(p.accentSoft)}, {QStringLiteral("@ACCENTDARK@"), accentDark},
        {QStringLiteral("@ACCENTHI@"), p.accent.lighter(115).name()}, {QStringLiteral("@ACCENT@"), c(p.accent)}, {QStringLiteral("@MUTED@"), c(p.textMuted)},
        {QStringLiteral("@WARN@"), c(p.warning)},       {QStringLiteral("@GOLD@"), c(p.selection)},    {QStringLiteral("@FIELD@"), c(p.field)},
        {QStringLiteral("@CHECK@"), check},             {QStringLiteral("@RADIO@"), radio},            {QStringLiteral("@DOWN@"), down}};
    for (const auto& entry : map) css.replace(entry.first, entry.second);
    Q_UNUSED(right);
    return css;
}

}
