#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace keff {

enum class PercentMode { Atom, Weight };
enum class DensityUnit { GramPerCm3, KgPerM3, AtomPerBarnCm };
enum class CompositionInput { Isotopes, Formula };

struct MaterialComponent {
    QString species;
    double percent = 0.0;
};

struct ThermalAssignment {
    QString nuclide;
    QString table;
};

struct Material {
    bool hole = false;
    QString presetName;
    CompositionInput input = CompositionInput::Isotopes;
    PercentMode percentMode = PercentMode::Atom;
    QVector<MaterialComponent> components;
    QString formula;
    double density = 0.0;
    DensityUnit densityUnit = DensityUnit::GramPerCm3;
    QVector<ThermalAssignment> thermal;
    double temperatureK = 0.0;

    bool isAssigned() const;
    QString label() const;
    QJsonObject toJson() const;
    static Material fromJson(const QJsonObject& object);
    static Material air();
    static Material fromPreset(const QString& presetName);
};

struct ResolvedNuclide {
    QString name;
    double atomFraction = 0.0;
    double weightFraction = 0.0;
    double atomDensity = 0.0;
};

struct ResolvedMaterial {
    bool ok = false;
    QVector<ResolvedNuclide> nuclides;
    double atomDensity = 0.0;
    double massDensity = 0.0;
    double meanAtomicMass = 0.0;
    QStringList errors;
    QStringList warnings;
};

struct FormulaEntry {
    QString species;
    double count = 1.0;
};

bool parseFormula(const QString& text, QVector<FormulaEntry>* entries, QString* error);
ResolvedMaterial resolveMaterial(const Material& material);

}
