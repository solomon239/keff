#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace keff {

struct NuclideName {
    QString symbol;
    int massNumber = 0;
    QString metastable;

    QString canonical() const;
};

struct PresetMaterial {
    QString name;
    QString category;
    double density = 0.0;
    QVector<QPair<QString, double>> components;
};

class ReferenceData {
public:
    static const ReferenceData& instance();

    bool isElement(const QString& symbol) const { return elements_.contains(symbol); }
    int atomicNumber(const QString& symbol) const { return elements_.value(symbol, 0); }
    QStringList elementSymbols() const;
    QVector<QPair<int, double>> naturalIsotopes(const QString& symbol) const;
    double atomicMass(const NuclideName& nuclide) const;
    double halfLife(const QString& nuclide) const;
    const QVector<PresetMaterial>& presets() const { return presets_; }
    QStringList presetCategories() const;

    static bool parseNuclide(const QString& text, NuclideName* out);

private:
    ReferenceData();

    QHash<QString, int> elements_;
    QHash<QString, QVector<QPair<int, double>>> abundances_;
    QHash<QString, double> masses_;
    QHash<QString, double> halfLives_;
    QVector<PresetMaterial> presets_;
};

}
