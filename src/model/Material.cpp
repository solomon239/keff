#include "model/Material.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>

#include "data/NuclearLibrary.h"
#include "data/ReferenceData.h"

namespace keff {

namespace {

constexpr double kAvogadroBarn = 0.602214076;

QString subscript(double count) {
    if (std::abs(count - 1.0) < 1e-9) return {};
    static const QString digits = QStringLiteral("₀₁₂₃₄₅₆₇₈₉");
    QString text = QString::number(count, 'g', 6);
    QString out;
    for (const QChar c : text) {
        if (c.isDigit()) out += digits[c.digitValue()];
        else if (c == QLatin1Char('.')) out += QStringLiteral("˙");
        else out += c;
    }
    return out;
}

bool isSpecies(const QString& token, QString* canonical) {
    static const QRegularExpression pattern(QStringLiteral("^(\\d+)?([A-Z][a-z]?)(\\d+)?(_m\\d+)?$"));
    const auto m = pattern.match(token);
    if (!m.hasMatch()) return false;
    const QString symbol = m.captured(2);
    if (!ReferenceData::instance().isElement(symbol)) return false;
    const QString prefix = m.captured(1);
    const QString suffix = m.captured(3);
    if (!prefix.isEmpty() && !suffix.isEmpty()) return false;
    if (!prefix.isEmpty()) {
        *canonical = symbol + prefix + m.captured(4);
    } else if (!suffix.isEmpty()) {
        *canonical = symbol + suffix + m.captured(4);
    } else {
        *canonical = symbol;
    }
    return true;
}

bool parseCompound(const QString& text, int& pos, QVector<FormulaEntry>& out, QString* error, bool nested);

bool readNumber(const QString& text, int& pos, double* value) {
    int start = pos;
    while (pos < text.size() && (text[pos].isDigit() || text[pos] == QLatin1Char('.'))) ++pos;
    if (pos == start) return false;
    *value = text.mid(start, pos - start).toDouble();
    return true;
}

bool parseCompound(const QString& text, int& pos, QVector<FormulaEntry>& out, QString* error, bool nested) {
    while (pos < text.size()) {
        const QChar c = text[pos];
        if (c == QLatin1Char(')')) {
            if (!nested) {
                *error = QStringLiteral("Unmatched closing parenthesis.");
                return false;
            }
            return true;
        }
        if (c == QLatin1Char('(')) {
            ++pos;
            QVector<FormulaEntry> inner;
            if (!parseCompound(text, pos, inner, error, true)) return false;
            if (pos >= text.size() || text[pos] != QLatin1Char(')')) {
                *error = QStringLiteral("Missing closing parenthesis.");
                return false;
            }
            ++pos;
            double multiplier = 1.0;
            readNumber(text, pos, &multiplier);
            for (FormulaEntry& e : inner) e.count *= multiplier;
            out += inner;
            continue;
        }
        QString massDigits;
        while (pos < text.size() && text[pos].isDigit()) massDigits += text[pos++];
        if (pos >= text.size() || !text[pos].isUpper()) {
            *error = QStringLiteral("A formula part must start with an element symbol.");
            return false;
        }
        QString symbol(text[pos++]);
        if (pos < text.size() && text[pos].isLower()) symbol += text[pos++];
        if (!ReferenceData::instance().isElement(symbol)) {
            *error = QStringLiteral("\"%1\" is not a known element.").arg(symbol);
            return false;
        }
        double count = 1.0;
        readNumber(text, pos, &count);
        out.append({massDigits.isEmpty() ? symbol : symbol + massDigits, count});
    }
    if (nested) {
        *error = QStringLiteral("Missing closing parenthesis.");
        return false;
    }
    return true;
}

}

bool parseFormula(const QString& text, QVector<FormulaEntry>* entries, QString* error) {
    QString dummy;
    QString& err = error ? *error : dummy;
    entries->clear();
    const QStringList tokens = text.split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
    if (tokens.isEmpty()) {
        err = QStringLiteral("Enter a formula such as H2O or 12C 1, 1H 2.");
        return false;
    }
    QVector<FormulaEntry> parsed;
    int lastStart = 0;
    for (const QString& token : tokens) {
        bool numeric = false;
        const double number = token.toDouble(&numeric);
        if (numeric) {
            if (parsed.isEmpty()) {
                err = QStringLiteral("A number must follow an element or isotope.");
                return false;
            }
            if (number <= 0.0) {
                err = QStringLiteral("Counts must be positive.");
                return false;
            }
            for (int i = lastStart; i < parsed.size(); ++i) parsed[i].count *= number;
            lastStart = parsed.size();
            continue;
        }
        lastStart = parsed.size();
        QString canonical;
        if (isSpecies(token, &canonical)) {
            QString symbolOnly = token;
            static const QRegularExpression pureNumberAfter(QStringLiteral("^[A-Z][a-z]?\\d+$"));
            if (pureNumberAfter.match(token).hasMatch()) {
                QVector<FormulaEntry> compound;
                int pos = 0;
                if (!parseCompound(token, pos, compound, &err, false)) return false;
                parsed += compound;
            } else {
                parsed.append({canonical, 1.0});
            }
            continue;
        }
        QVector<FormulaEntry> compound;
        int pos = 0;
        if (!parseCompound(token, pos, compound, &err, false)) return false;
        parsed += compound;
    }
    QVector<FormulaEntry> merged;
    for (const FormulaEntry& e : parsed) {
        auto it = std::find_if(merged.begin(), merged.end(), [&](const FormulaEntry& m) { return m.species == e.species; });
        if (it == merged.end()) merged.append(e);
        else it->count += e.count;
    }
    *entries = merged;
    return !merged.isEmpty();
}

bool Material::isAssigned() const {
    if (hole) return true;
    if (density <= 0.0) return false;
    if (input == CompositionInput::Formula) return !formula.trimmed().isEmpty();
    return !components.isEmpty();
}

QString Material::label() const {
    if (hole) return QStringLiteral("Hole");
    if (!presetName.isEmpty()) return presetName;
    if (input == CompositionInput::Formula) {
        QVector<FormulaEntry> entries;
        if (!parseFormula(formula, &entries, nullptr)) return {};
        QString text;
        for (const FormulaEntry& e : entries) text += e.species + subscript(e.count);
        return text;
    }
    QVector<MaterialComponent> sorted = components;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.percent > b.percent; });
    QStringList names;
    for (int i = 0; i < sorted.size() && i < 3; ++i)
        if (!sorted[i].species.isEmpty()) names << sorted[i].species;
    QString text = names.join(QLatin1Char('-'));
    if (sorted.size() > 3) text += QStringLiteral("+");
    return text;
}

QJsonObject Material::toJson() const {
    QJsonObject o;
    o["hole"] = hole;
    o["preset"] = presetName;
    o["input"] = input == CompositionInput::Formula ? "formula" : "isotopes";
    o["percent_mode"] = percentMode == PercentMode::Weight ? "weight" : "atom";
    QJsonArray comps;
    for (const MaterialComponent& c : components) comps.append(QJsonObject{{"species", c.species}, {"percent", c.percent}});
    o["components"] = comps;
    o["formula"] = formula;
    o["density"] = density;
    o["density_unit"] = densityUnit == DensityUnit::KgPerM3 ? "kg/m3" : (densityUnit == DensityUnit::AtomPerBarnCm ? "atom/b-cm" : "g/cm3");
    QJsonArray th;
    for (const ThermalAssignment& t : thermal) th.append(QJsonObject{{"nuclide", t.nuclide}, {"table", t.table}});
    o["thermal"] = th;
    if (temperatureK > 0.0) o["temperature"] = temperatureK;
    return o;
}

Material Material::fromJson(const QJsonObject& o) {
    Material m;
    m.hole = o.value("hole").toBool();
    m.presetName = o.value("preset").toString();
    m.input = o.value("input").toString() == "formula" ? CompositionInput::Formula : CompositionInput::Isotopes;
    m.percentMode = o.value("percent_mode").toString() == "weight" ? PercentMode::Weight : PercentMode::Atom;
    for (const QJsonValue& v : o.value("components").toArray())
        m.components.append({v.toObject().value("species").toString(), v.toObject().value("percent").toDouble()});
    m.formula = o.value("formula").toString();
    m.density = o.value("density").toDouble();
    const QString unit = o.value("density_unit").toString();
    m.densityUnit = unit == "kg/m3" ? DensityUnit::KgPerM3 : (unit == "atom/b-cm" ? DensityUnit::AtomPerBarnCm : DensityUnit::GramPerCm3);
    for (const QJsonValue& v : o.value("thermal").toArray())
        m.thermal.append({v.toObject().value("nuclide").toString(), v.toObject().value("table").toString()});
    m.temperatureK = o.value("temperature").toDouble(0.0);
    return m;
}

Material Material::fromPreset(const QString& presetName) {
    Material m;
    for (const PresetMaterial& p : ReferenceData::instance().presets()) {
        if (p.name != presetName) continue;
        m.presetName = p.name;
        m.percentMode = PercentMode::Atom;
        m.density = p.density;
        for (const auto& c : p.components) m.components.append({c.first, c.second * 100.0});
        break;
    }
    return m;
}

Material Material::air() {
    for (const PresetMaterial& p : ReferenceData::instance().presets())
        if (p.name.startsWith(QStringLiteral("Air (dry"))) return fromPreset(p.name);
    return {};
}

ResolvedMaterial resolveMaterial(const Material& material) {
    ResolvedMaterial result;
    const ReferenceData& ref = ReferenceData::instance();
    const NuclearLibrary& library = NuclearLibrary::instance();

    QVector<MaterialComponent> input;
    PercentMode mode = material.percentMode;
    if (material.input == CompositionInput::Formula) {
        QVector<FormulaEntry> entries;
        QString error;
        if (!parseFormula(material.formula, &entries, &error)) {
            result.errors << error;
            return result;
        }
        for (const FormulaEntry& e : entries) input.append({e.species, e.count});
        mode = PercentMode::Atom;
    } else {
        input = material.components;
    }
    if (input.isEmpty()) {
        result.errors << QStringLiteral("No composition is defined.");
        return result;
    }

    struct Entry {
        NuclideName id;
        double amount;
    };
    QVector<Entry> expanded;
    for (const MaterialComponent& c : input) {
        if (c.percent <= 0.0) {
            result.errors << QStringLiteral("\"%1\" must have a percentage above zero.").arg(c.species);
            continue;
        }
        NuclideName nuclide;
        if (ReferenceData::parseNuclide(c.species, &nuclide)) {
            if (!ref.isElement(nuclide.symbol) || ref.atomicMass(nuclide) <= 0.0) {
                result.errors << QStringLiteral("\"%1\" is not a recognised isotope.").arg(c.species);
                continue;
            }
            expanded.append({nuclide, c.percent});
            continue;
        }
        if (!ref.isElement(c.species)) {
            result.errors << QStringLiteral("\"%1\" is not a recognised element or isotope.").arg(c.species);
            continue;
        }
        const auto natural = ref.naturalIsotopes(c.species);
        QVector<QPair<int, double>> usable;
        double usableSum = 0.0, totalSum = 0.0;
        for (const auto& iso : natural) {
            totalSum += iso.second;
            const QString name = c.species + QString::number(iso.first);
            if (!library.status().loaded || library.hasNuclide(name)) {
                usable.append(iso);
                usableSum += iso.second;
            }
        }
        if (usable.isEmpty() && library.status().loaded && library.hasNuclide(c.species + QStringLiteral("0"))) {
            NuclideName id;
            id.symbol = c.species;
            id.massNumber = 0;
            expanded.append({id, c.percent});
            continue;
        }
        if (usable.isEmpty()) {
            result.errors << QStringLiteral("No natural isotope of %1 is available in the nuclear data library.").arg(c.species);
            continue;
        }
        if (usableSum < totalSum - 1e-9)
            result.warnings << QStringLiteral("Some natural isotopes of %1 are missing from the library; the rest were renormalized.").arg(c.species);
        for (const auto& iso : usable) {
            NuclideName id;
            id.symbol = c.species;
            id.massNumber = iso.first;
            expanded.append({id, c.percent * iso.second / usableSum});
        }
    }
    if (!result.errors.isEmpty() || expanded.isEmpty()) return result;

    QHash<QString, int> index;
    QVector<ResolvedNuclide> out;
    QVector<double> massOf;
    QVector<double> rawAmount;
    for (const Entry& e : expanded) {
        const QString name = e.id.canonical();
        double mass = ref.atomicMass(e.id);
        if (e.id.massNumber == 0) {
            mass = 0.0;
            for (const auto& iso : ref.naturalIsotopes(e.id.symbol)) {
                NuclideName iid;
                iid.symbol = e.id.symbol;
                iid.massNumber = iso.first;
                mass += iso.second * ref.atomicMass(iid);
            }
        }
        if (library.status().loaded && !library.hasNuclide(name))
            result.warnings << QStringLiteral("%1 is not in the nuclear data library.").arg(name);
        double amount = e.amount;
        if (mode == PercentMode::Weight) amount = e.amount / mass;
        if (index.contains(name)) {
            rawAmount[index[name]] += amount;
        } else {
            index.insert(name, out.size());
            ResolvedNuclide r;
            r.name = name;
            out.append(r);
            massOf.append(mass);
            rawAmount.append(amount);
        }
    }
    double atomSum = 0.0;
    for (double a : rawAmount) atomSum += a;
    double meanMass = 0.0;
    for (int i = 0; i < out.size(); ++i) {
        out[i].atomFraction = rawAmount[i] / atomSum;
        meanMass += out[i].atomFraction * massOf[i];
    }
    for (int i = 0; i < out.size(); ++i) out[i].weightFraction = out[i].atomFraction * massOf[i] / meanMass;

    if (material.density <= 0.0) {
        result.errors << QStringLiteral("The density must be above zero.");
        return result;
    }
    double atomDensity;
    double massDensity;
    switch (material.densityUnit) {
    case DensityUnit::GramPerCm3:
        massDensity = material.density;
        atomDensity = massDensity * kAvogadroBarn / meanMass;
        break;
    case DensityUnit::KgPerM3:
        massDensity = material.density / 1000.0;
        atomDensity = massDensity * kAvogadroBarn / meanMass;
        break;
    case DensityUnit::AtomPerBarnCm:
        atomDensity = material.density;
        massDensity = atomDensity * meanMass / kAvogadroBarn;
        break;
    }
    for (ResolvedNuclide& n : out) n.atomDensity = n.atomFraction * atomDensity;
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.atomFraction > b.atomFraction; });
    result.nuclides = out;
    result.atomDensity = atomDensity;
    result.massDensity = massDensity;
    result.meanAtomicMass = meanMass;
    result.ok = true;
    return result;
}

}
