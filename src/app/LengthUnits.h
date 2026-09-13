#pragma once

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QObject>

#include "model/Units.h"

namespace keff {

class Document;

class LengthUnits : public QObject {
    Q_OBJECT
public:
    static LengthUnits& instance();
    LengthUnit unit() const { return unit_; }
    void setUnit(LengthUnit unit);
    double show(double centimetres) const { return units::fromCentimetres(centimetres, unit_); }
    double read(double displayed) const { return units::toCentimetres(displayed, unit_); }
    QString symbol() const { return units::symbol(unit_); }
    QString format(double centimetres, int decimals = 3) const;

signals:
    void changed();

private:
    LengthUnit unit_ = LengthUnit::Centimetre;
};

class LengthSpinBox : public QDoubleSpinBox {
    Q_OBJECT
public:
    explicit LengthSpinBox(QWidget* parent = nullptr);
    QString textFromValue(double value) const override;
    double valueFromText(const QString& text) const override;
    QValidator::State validate(QString& input, int& pos) const override;

private:
    void refreshUnit();
};

QComboBox* installUnitControls(Document* doc, QHBoxLayout* layout, QComboBox* snap);

}
