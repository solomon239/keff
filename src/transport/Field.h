#pragma once

#include <QString>
#include <QStringList>
#include <vector>

#include "transport/Simulation.h"

namespace keff::transport {

struct FieldRequest {
    QString name;
    QStringList particles;
    int group = -1;
    int timeIndex = 0;
};

struct Field {
    bool ok = false;
    int nx = 1;
    int ny = 1;
    int nz = 1;
    Vec3 lo;
    Vec3 hi;
    std::vector<double> mean;
    std::vector<double> stdev;
    QString units;
    QString scoreLabel;
    int nt = 1;
    double timeLo = 0.0;
    double timeHi = 0.0;
};

QStringList tallyNames(const SimulationResults& results);
QStringList tallyParticles(const SimulationResults& results, const QString& name);
std::vector<double> tallyEnergyEdges(const SimulationResults& results, const QString& name);
Field extractField(const SimulationResults& results, const FieldRequest& request);

}
