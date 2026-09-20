#pragma once

#include <QJsonObject>
#include <QString>

#include "transport/Simulation.h"

namespace keff::transport {

QJsonObject resultsToJson(const SimulationResults& results);
bool resultsFromJson(const QJsonObject& object, SimulationResults* results, QString* error);
bool saveResults(const QString& path, const SimulationResults& results, QString* error);
bool loadResults(const QString& path, SimulationResults* results, QString* error);

QString scoreLabel(ScoreKind kind);

}
