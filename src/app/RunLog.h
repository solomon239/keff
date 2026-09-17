#pragma once

#include <QString>

#include "model/Project.h"
#include "transport/Simulation.h"

namespace keff::runlog {

QString write(const Project& project, const transport::SimulationResults& results, const QString& libraryPath);
QStringList recent(int count);

}
