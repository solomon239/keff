#include "model/Units.h"

#include <QVector>

namespace keff::units {

namespace {

struct Entry {
    LengthUnit unit;
    const char* key;
    const char* symbol;
    const char* name;
    double centimetres;
    int extraDecimals;
};

const Entry kEntries[] = {
    {LengthUnit::Millimetre, "mm", "mm", "Millimeters (mm)", 0.1, 0},
    {LengthUnit::Centimetre, "cm", "cm", "Centimeters (cm)", 1.0, 0},
    {LengthUnit::Metre, "m", "m", "Meters (m)", 100.0, 2},
    {LengthUnit::Inch, "in", "in", "Inches (in)", 2.54, 0},
    {LengthUnit::Micrometre, "um", "\xC2\xB5m", "Micrometers (\xC2\xB5m)", 1.0e-4, 0},
};

const Entry& entry(LengthUnit unit) {
    for (const Entry& e : kEntries)
        if (e.unit == unit) return e;
    return kEntries[1];
}

}

double centimetresPer(LengthUnit unit) { return entry(unit).centimetres; }
double fromCentimetres(double centimetres, LengthUnit unit) { return centimetres / entry(unit).centimetres; }
double toCentimetres(double value, LengthUnit unit) { return value * entry(unit).centimetres; }
QString symbol(LengthUnit unit) { return QString::fromUtf8(entry(unit).symbol); }
QString key(LengthUnit unit) { return QString::fromLatin1(entry(unit).key); }
QString displayName(LengthUnit unit) { return QString::fromUtf8(entry(unit).name); }
int extraDecimals(LengthUnit unit) { return entry(unit).extraDecimals; }

LengthUnit fromKey(const QString& k, bool* ok) {
    for (const Entry& e : kEntries)
        if (k == QLatin1String(e.key)) {
            if (ok) *ok = true;
            return e.unit;
        }
    if (ok) *ok = false;
    return LengthUnit::Centimetre;
}

QStringList allKeys() {
    QStringList list;
    for (const Entry& e : kEntries) list << QString::fromLatin1(e.key);
    return list;
}

QVector<double> snapSizes(LengthUnit unit) {
    QVector<double> display;
    switch (unit) {
    case LengthUnit::Millimetre: display = {1.0, 5.0, 10.0, 20.0, 50.0, 100.0}; break;
    case LengthUnit::Centimetre: display = {0.1, 0.5, 1.0, 2.0, 5.0, 10.0}; break;
    case LengthUnit::Metre: display = {0.001, 0.005, 0.01, 0.05, 0.1, 1.0}; break;
    case LengthUnit::Inch: display = {0.05, 0.25, 0.5, 1.0, 2.0, 5.0}; break;
    case LengthUnit::Micrometre: display = {0.1, 0.5, 1.0, 2.0, 5.0, 10.0}; break;
    }
    QVector<double> centimetres;
    for (double v : display) centimetres.append(toCentimetres(v, unit));
    return centimetres;
}

}
