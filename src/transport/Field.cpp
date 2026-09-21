#include "transport/Field.h"

#include <algorithm>
#include <cmath>

#include "transport/ResultsIO.h"

namespace keff::transport {

QStringList tallyNames(const SimulationResults& results) {
    QStringList names;
    for (const TallyResult& t : results.tallies)
        if (!names.contains(t.def.name)) names << t.def.name;
    return names;
}

QStringList tallyParticles(const SimulationResults& results, const QString& name) {
    QStringList list;
    for (const TallyResult& t : results.tallies)
        if (t.def.name == name && !list.contains(t.particle)) list << t.particle;
    return list;
}

std::vector<double> tallyEnergyEdges(const SimulationResults& results, const QString& name) {
    for (const TallyResult& t : results.tallies)
        if (t.def.name == name) return t.ne > 1 ? t.energyEdges : std::vector<double>{};
    return {};
}

Field extractField(const SimulationResults& results, const FieldRequest& request) {
    Field f;
    std::vector<int> members;
    for (std::size_t i = 0; i < results.tallies.size(); ++i) {
        const TallyResult& t = results.tallies[i];
        if (t.def.name == request.name && request.particles.contains(t.particle)) members.push_back(static_cast<int>(i));
    }
    if (members.empty()) return f;
    const TallyResult& first = results.tallies[static_cast<std::size_t>(members.front())];
    f.nx = first.nx;
    f.ny = first.ny;
    f.nz = first.nz;
    f.lo = first.lo;
    f.hi = first.hi;
    f.units = first.units;
    f.scoreLabel = scoreLabel(first.score);
    f.nt = first.nt;
    f.timeLo = first.timeLo;
    f.timeHi = first.timeHi;
    const std::size_t voxels = static_cast<std::size_t>(f.nx) * static_cast<std::size_t>(f.ny) * static_cast<std::size_t>(f.nz);
    const int slot = request.group < 0 || first.ne <= 1 ? (first.ne > 1 ? first.ne : 0) : std::min(request.group, first.ne - 1);
    const int time = std::clamp(request.timeIndex, 0, std::max(0, first.nt - 1));
    const std::size_t offset = (static_cast<std::size_t>(time) * static_cast<std::size_t>(first.slotCount()) + static_cast<std::size_t>(slot)) * voxels;
    f.mean.assign(voxels, 0.0);
    std::vector<double> variance(voxels, 0.0);
    for (const int m : members) {
        const TallyResult& t = results.tallies[static_cast<std::size_t>(m)];
        for (std::size_t b = 0; b < voxels; ++b) {
            f.mean[b] += t.mean[offset + b];
            variance[b] += t.stdev[offset + b] * t.stdev[offset + b];
        }
    }
    for (const TallyCovariance& c : results.covariances) {
        if (std::find(members.begin(), members.end(), c.a) == members.end() || std::find(members.begin(), members.end(), c.b) == members.end()) continue;
        for (std::size_t b = 0; b < voxels; ++b) variance[b] += 2.0 * c.value[offset + b];
    }
    f.stdev.assign(voxels, 0.0);
    for (std::size_t b = 0; b < voxels; ++b) f.stdev[b] = std::sqrt(std::max(0.0, variance[b]));
    f.ok = true;
    return f;
}

}
