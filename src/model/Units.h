#pragma once

#include <QString>
#include <QStringList>

namespace keff {

enum class LengthUnit { Millimetre, Centimetre, Metre, Inch, Micrometre };

namespace units {

double centimetresPer(LengthUnit unit);
double fromCentimetres(double centimetres, LengthUnit unit);
double toCentimetres(double value, LengthUnit unit);
QString symbol(LengthUnit unit);
QString key(LengthUnit unit);
QString displayName(LengthUnit unit);
LengthUnit fromKey(const QString& key, bool* ok = nullptr);
QStringList allKeys();
int extraDecimals(LengthUnit unit);
QVector<double> snapSizes(LengthUnit unit);

}

}
