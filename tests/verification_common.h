#pragma once

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"

namespace verification {

inline QJsonArray pair(const std::vector<double>& v) {
    double mean = 0.0;
    for (double x : v) mean += x;
    mean /= std::max<std::size_t>(v.size(), 1);
    double s = 0.0;
    for (double x : v) s += (x - mean) * (x - mean);
    const double se = v.size() > 1 ? std::sqrt(s / static_cast<double>(v.size() - 1) / static_cast<double>(v.size())) : 0.0;
    return {mean, se};
}

inline bool loadProject(const QString& path, keff::Project* project) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    *project = keff::Project::fromJson(QJsonDocument::fromJson(f.readAll()).object());
    return true;
}

inline bool runCase(const QString& path, int runs, QJsonObject* out, QString* error) {
    using namespace keff;
    using namespace keff::transport;
    Project project;
    if (!loadProject(path, &project)) {
        *error = "cannot read project";
        return false;
    }
    QStringList warnings;
    auto model = TransportModel::build(project, TransportOptions{}, error, &warnings, nullptr);
    if (!model) return false;
    std::map<QString, std::vector<std::vector<double>>> sums;
    std::vector<double> leak, kvalues, kerrors;
    double leakError = 0.0;
    QJsonArray lo, hi;
    const int seed0 = project.settings.seed;
    double seconds = 0.0;
    for (int run = 0; run < runs; ++run) {
        project.settings.seed = seed0 + 37 * run;
        const SimulationResults res = runSimulation(project, *model, RunCallbacks{});
        if (!res.ok) {
            *error = res.error;
            return false;
        }
        seconds += res.seconds;
        leak.push_back(res.leakage.mean);
        leakError = res.leakage.stdev;
        kvalues.push_back(res.kCombined.mean);
        kerrors.push_back(res.kCombined.stdev);
        for (const TallyResult& t : res.tallies) {
            const std::size_t voxels = static_cast<std::size_t>(t.nx) * static_cast<std::size_t>(t.ny) * static_cast<std::size_t>(t.nz);
            const double volume = (t.hi.x - t.lo.x) / t.nx * ((t.hi.y - t.lo.y) / t.ny) * ((t.hi.z - t.lo.z) / t.nz);
            const std::size_t slotValues = static_cast<std::size_t>(t.slotCount()) * static_cast<std::size_t>(t.nt);
            auto& store = sums[t.def.name + "|" + t.particle];
            store.resize(slotValues);
            for (std::size_t s = 0; s < slotValues; ++s) {
                double total = 0.0;
                for (std::size_t i = 0; i < voxels; ++i) total += t.mean[s * voxels + i];
                store[s].push_back(total * volume);
            }
            if (lo.isEmpty()) {
                lo = {t.lo.x, t.lo.y, t.lo.z};
                hi = {t.hi.x, t.hi.y, t.hi.z};
            }
        }
    }
    QJsonObject tallies;
    for (const auto& [key, slotValues] : sums) {
        QJsonArray a;
        for (const auto& s : slotValues) a.append(pair(s));
        tallies[key] = a;
    }
    (*out)["tallies"] = tallies;
    (*out)["leakage"] = runs > 1 ? pair(leak) : QJsonArray{leak.front(), leakError};
    if (project.mode == SimMode::Eigenvalue) (*out)["k"] = runs > 1 ? pair(kvalues) : QJsonArray{kvalues.front(), kerrors.front()};
    (*out)["mesh_lo"] = lo;
    (*out)["mesh_hi"] = hi;
    (*out)["world_lo"] = QJsonArray{model->world.lo.x, model->world.lo.y, model->world.lo.z};
    (*out)["world_hi"] = QJsonArray{model->world.hi.x, model->world.hi.y, model->world.hi.z};
    (*out)["seconds"] = seconds;
    return true;
}

}
