#include "data/ReferenceData.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QResource>
#include <algorithm>

static void initResources() { Q_INIT_RESOURCE(keff); }

namespace keff {

namespace {

QJsonObject loadObject(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

}

QString NuclideName::canonical() const {
    return symbol + QString::number(massNumber) + metastable;
}

const ReferenceData& ReferenceData::instance() {
    static const ReferenceData data;
    return data;
}

ReferenceData::ReferenceData() {
    initResources();
    const QJsonObject elements = loadObject(QStringLiteral(":/data/elements.json"));
    for (auto it = elements.begin(); it != elements.end(); ++it) elements_.insert(it.key(), it.value().toInt());

    const QJsonObject abundances = loadObject(QStringLiteral(":/data/natural_abundances.json"));
    static const QRegularExpression pattern(QStringLiteral("^([A-Z][a-z]?)(\\d+)$"));
    for (auto it = abundances.begin(); it != abundances.end(); ++it) {
        const auto m = pattern.match(it.key());
        if (!m.hasMatch()) continue;
        abundances_[m.captured(1)].append({m.captured(2).toInt(), it.value().toDouble()});
    }
    for (auto& list : abundances_)
        std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    const QJsonObject masses = loadObject(QStringLiteral(":/data/atomic_masses.json"));
    for (auto it = masses.begin(); it != masses.end(); ++it) masses_.insert(it.key(), it.value().toDouble());

    const QJsonObject halfLives = loadObject(QStringLiteral(":/data/half_life.json"));
    for (auto it = halfLives.begin(); it != halfLives.end(); ++it) halfLives_.insert(it.key().toLower(), it.value().toDouble());

    QFile file(QStringLiteral(":/data/material_presets.json"));
    if (file.open(QIODevice::ReadOnly)) {
        for (const QJsonValue& v : QJsonDocument::fromJson(file.readAll()).array()) {
            const QJsonObject o = v.toObject();
            PresetMaterial p;
            p.name = o.value("name").toString();
            p.category = o.value("category").toString();
            p.density = o.value("density").toDouble();
            const QJsonObject els = o.value("elements").toObject();
            for (auto it = els.begin(); it != els.end(); ++it) p.components.append({it.key(), it.value().toDouble()});
            const QJsonObject nucs = o.value("nuclides").toObject();
            for (auto it = nucs.begin(); it != nucs.end(); ++it) p.components.append({it.key(), it.value().toDouble()});
            presets_.append(p);
        }
    }
}

QStringList ReferenceData::elementSymbols() const {
    QStringList list = elements_.keys();
    std::sort(list.begin(), list.end(), [this](const QString& a, const QString& b) { return elements_[a] < elements_[b]; });
    return list;
}

QVector<QPair<int, double>> ReferenceData::naturalIsotopes(const QString& symbol) const {
    return abundances_.value(symbol);
}

double ReferenceData::atomicMass(const NuclideName& nuclide) const {
    return masses_.value(nuclide.symbol + QString::number(nuclide.massNumber), 0.0);
}

double ReferenceData::halfLife(const QString& nuclide) const {
    return halfLives_.value(nuclide.toLower(), -1.0);
}

QStringList ReferenceData::presetCategories() const {
    QStringList list;
    for (const PresetMaterial& p : presets_)
        if (!list.contains(p.category)) list.append(p.category);
    std::sort(list.begin(), list.end());
    return list;
}

bool ReferenceData::parseNuclide(const QString& text, NuclideName* out) {
    static const QRegularExpression pattern(QStringLiteral("^([A-Z][a-z]?)(\\d+)(_m\\d+)?$"));
    const auto m = pattern.match(text.trimmed());
    if (!m.hasMatch()) return false;
    if (out) {
        out->symbol = m.captured(1);
        out->massNumber = m.captured(2).toInt();
        out->metastable = m.captured(3);
    }
    return true;
}

}
