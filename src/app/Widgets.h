#pragma once

#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVector>

namespace keff {

class SciEdit : public QLineEdit {
    Q_OBJECT
public:
    explicit SciEdit(QWidget* parent = nullptr);
    double value() const { return text().toDouble(); }
    void setValue(double v);
signals:
    void valueEdited(double v);
};

class PanelHeader : public QFrame {
    Q_OBJECT
public:
    explicit PanelHeader(const QString& title, QWidget* parent = nullptr);
    void setBadge(const QString& text);
    void addTrailing(QWidget* widget);

private:
    QLabel* badge_;
    QHBoxLayout* layout_;
};

class ElidedLabel : public QLabel {
    Q_OBJECT
public:
    explicit ElidedLabel(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* e) override;
};

class AutoText : public QTextBrowser {
    Q_OBJECT
public:
    explicit AutoText(QWidget* parent = nullptr);
    void setHtml(const QString& html);
    void setText(const QString& html) { setHtml(html); }

protected:
    void resizeEvent(QResizeEvent* e) override;

private:
    void fit();
};

class SectionHeader : public QFrame {
    Q_OBJECT
public:
    SectionHeader(const QString& title, bool nested, QWidget* parent = nullptr);
    void setExpanded(bool expanded);
    void setSummary(const QString& text, bool warn);
    void setTitle(const QString& title);

signals:
    void clicked();

protected:
    void mouseReleaseEvent(QMouseEvent* e) override;

private:
    QLabel* chevron_;
    QLabel* title_;
    ElidedLabel* summary_;
};

class Section : public QFrame {
    Q_OBJECT
public:
    explicit Section(const QString& title, QWidget* parent = nullptr, bool nested = false);
    QVBoxLayout* body() { return body_; }
    void setExpanded(bool expanded);
    bool isExpanded() const { return expanded_; }
    void setSummary(const QString& text, bool warn = false);
    void setTitle(const QString& title) { header_->setTitle(title); }
    void setCard(bool card);

signals:
    void toggled(bool expanded);

private:
    SectionHeader* header_;
    QWidget* content_;
    QVBoxLayout* body_;
    bool expanded_ = false;
};

class FormGrid : public QGridLayout {
public:
    explicit FormGrid(QWidget* parent = nullptr);
    QLabel* addRow(const QString& label, QWidget* field);
    QLabel* addWide(const QString& label, QWidget* field);
    void addFull(QWidget* widget);
    void setRowVisible(QWidget* field, bool visible);
    void clear();

private:
    struct Row {
        QLabel* label;
        QWidget* field;
    };
    QVector<Row> rows_;
    int next_ = 0;
};

QWidget* centeredColumn(QWidget* content, int maxWidth);
QWidget* evenRow(const QList<QWidget*>& widgets, int spacing = 6);
void relaxMinimumSizes(QWidget* root);

QSpinBox* makeIntSpin(int minimum, int maximum);
QDoubleSpinBox* makeSpin(double minimum, double maximum, int decimals, const QString& suffix = {}, double step = 1.0);
QLabel* mutedLabel(const QString& text, QWidget* parent = nullptr);
QLabel* headingLabel(const QString& text, QWidget* parent = nullptr);
void setReason(QWidget* widget, bool enabled, const QString& reasonWhenDisabled, const QString& tooltipWhenEnabled = {});

}
