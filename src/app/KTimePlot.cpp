#include "app/KTimePlot.h"

#include <algorithm>

#include "app/Theme.h"

namespace keff {

KTimePlot::KTimePlot(QWidget* parent) : PlotWidget(parent) {
    setTitle(QStringLiteral("k-effective in each time step"));
}

bool KTimePlot::setSteps(const std::vector<transport::StepEstimate>& steps) {
    if (steps.empty()) return false;
    const double span = steps.back().timeHi - steps.front().timeLo;
    const double unit = span < 1e-6 ? 1e9 : span < 1e-3 ? 1e6 : span < 1.0 ? 1e3 : 1.0;
    const QString unitName = span < 1e-6 ? QStringLiteral("ns") : span < 1e-3 ? QStringLiteral("µs") : span < 1.0 ? QStringLiteral("ms") : QStringLiteral("s");
    setAxisLabels(QStringLiteral("Time (%1)").arg(unitName), QStringLiteral("k-effective"));
    PlotSeries s;
    s.name = QStringLiteral("k-effective");
    s.color = theme::palette().accent;
    for (const transport::StepEstimate& e : steps) {
        s.points.append(QPointF(e.time * unit, e.kCombined.mean));
        s.sigma.append(e.kCombined.stdev);
    }
    setSeries({s});
    setReferenceLine(1.0, QStringLiteral("critical"));
    return true;
}

}
