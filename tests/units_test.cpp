#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <cstdio>

#include "model/Project.h"
#include "model/Units.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-78s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

bool close(double a, double b, double rel = 1e-13) { return std::abs(a - b) <= rel * std::max(1.0, std::max(std::abs(a), std::abs(b))); }

Project sample() {
    Project p;
    p.title = "Units";
    Body b;
    b.id = p.newId();
    b.kind = BodyKind::Primitive;
    b.primitive = PrimitiveKind::Cuboid;
    b.params = {12.7, 25.4, 3.5, 0.0};
    b.transform.position = {2.54, -7.62, 10.0};
    b.material.components = {{"H1", 66.7}, {"O16", 33.3}};
    b.material.density = 1.0;
    p.bodies.push_back(b);
    return p;
}

}

int main() {
    check(close(units::centimetresPer(LengthUnit::Centimetre), 1.0), "1 cm is 1 cm");
    check(close(units::centimetresPer(LengthUnit::Millimetre), 0.1), "1 mm is 0.1 cm");
    check(close(units::centimetresPer(LengthUnit::Metre), 100.0), "1 m is 100 cm");
    check(close(units::centimetresPer(LengthUnit::Inch), 2.54), "1 in is 2.54 cm");

    const LengthUnit all[] = {LengthUnit::Millimetre, LengthUnit::Centimetre, LengthUnit::Metre, LengthUnit::Inch};
    bool roundTrip = true;
    for (LengthUnit u : all)
        for (double v : {0.0, 1e-4, 0.37, 1.0, 12.7, 1234.5678, -42.0, 1e6}) {
            const double there = units::fromCentimetres(v, u);
            roundTrip = roundTrip && close(units::toCentimetres(there, u), v);
        }
    check(roundTrip, "centimetres to every unit and back is exact to 1e-13");
    check(close(units::fromCentimetres(25.4, LengthUnit::Inch), 10.0), "25.4 cm is 10 in");
    check(close(units::fromCentimetres(5.0, LengthUnit::Millimetre), 50.0), "5 cm is 50 mm");
    check(close(units::fromCentimetres(250.0, LengthUnit::Metre), 2.5), "250 cm is 2.5 m");

    bool keys = true;
    for (LengthUnit u : all) {
        bool ok = false;
        keys = keys && units::fromKey(units::key(u), &ok) == u && ok;
    }
    check(keys, "every unit key parses back to its unit");
    bool ok = true;
    check(units::fromKey("furlong", &ok) == LengthUnit::Centimetre && !ok, "an unknown key falls back to centimetres and reports failure");
    check(units::allKeys().size() == 5, "five units are offered");

    bool snapOk = true;
    for (LengthUnit u : all) {
        const QVector<double> s = units::snapSizes(u);
        snapOk = snapOk && s.size() == 6;
        for (int i = 1; i < s.size(); ++i) snapOk = snapOk && s[i] > s[i - 1];
    }
    check(snapOk, "snap sizes are six increasing values for each unit");
    check(close(units::snapSizes(LengthUnit::Inch)[3], 2.54), "the 1 in snap is 2.54 cm");

    const Project cm = sample();
    const QJsonObject cmJson = cm.toJson();
    check(!cmJson.contains("length_unit"), "a centimetre project writes no unit key, so existing files are unchanged");

    Project inch = sample();
    inch.lengthUnit = LengthUnit::Inch;
    const QJsonObject inchJson = inch.toJson();
    check(inchJson.value("length_unit").toString() == "in", "an inch project writes the unit key");
    check(QJsonDocument(inchJson.value("bodies").toArray()).toJson() == QJsonDocument(cmJson.value("bodies").toArray()).toJson(),
          "body geometry in the file is identical whatever the display unit (stored in cm)");

    const Project back = Project::fromJson(inchJson);
    check(back.lengthUnit == LengthUnit::Inch, "the unit survives a file round trip");
    check(close(back.bodies[0].params[0], 12.7) && close(back.bodies[0].transform.position.y, -7.62), "geometry survives the round trip unchanged");

    Project mm = sample();
    mm.lengthUnit = LengthUnit::Millimetre;
    check(QJsonDocument(Project::fromJson(mm.toJson()).toJson()).toJson() == QJsonDocument(mm.toJson()).toJson(), "a millimetre project is stable under save and load");

    QJsonObject legacy = cmJson;
    legacy.remove("length_unit");
    check(Project::fromJson(legacy).lengthUnit == LengthUnit::Centimetre, "a file without the unit key opens in centimetres");
    check(QJsonDocument(Project::fromJson(legacy).toJson()).toJson() == QJsonDocument(cmJson).toJson(), "a legacy file re-saves bit for bit the same");

    std::printf(failures == 0 ? "INTERFACE UNITS PASSED\n" : "INTERFACE UNITS FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
