#pragma once

#include <vector>

#include "app/PlotWidget.h"
#include "transport/Simulation.h"

namespace keff {

class KTimePlot : public PlotWidget {
    Q_OBJECT
public:
    explicit KTimePlot(QWidget* parent = nullptr);
    bool setSteps(const std::vector<transport::StepEstimate>& steps);
};

}
