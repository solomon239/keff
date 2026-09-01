#pragma once

#include "transport/Simulation.h"

namespace keff::transport {

SimulationResults runQuasiStatic(const Project& project, TransportModel& model, const RunCallbacks& callbacks);

}
