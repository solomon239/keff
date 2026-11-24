#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "model/Tutorial.h"
#include "transport/Simulation.h"
#include "transport/TransportModel.h"

using namespace keff;
using namespace keff::transport;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("%-120s %s\n", what.c_str(), ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

QByteArray readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}

struct Measured {
    double value = 0.0;
    double sigma = 0.0;
};

bool run(Project project, SimulationResults* out, QString* error) {
    TransportOptions options;
    QStringList warnings;
    auto model = TransportModel::build(project, options, error, &warnings, nullptr);
    if (!model) return false;
    RunCallbacks cb;
    *out = runSimulation(project, *model, cb);
    if (!out->ok) *error = out->error;
    return out->ok;
}

double tallyValue(const TallyResult& t, double x, double y, double z) {
    const int ix = std::min(t.nx - 1, std::max(0, static_cast<int>((x - t.lo.x) / (t.hi.x - t.lo.x) * t.nx)));
    const int iy = std::min(t.ny - 1, std::max(0, static_cast<int>((y - t.lo.y) / (t.hi.y - t.lo.y) * t.ny)));
    const int iz = std::min(t.nz - 1, std::max(0, static_cast<int>((z - t.lo.z) / (t.hi.z - t.lo.z) * t.nz)));
    return t.mean[(static_cast<std::size_t>(ix) * t.ny + iy) * t.nz + iz];
}

bool measure(const QString& id, const QString& metric, const QJsonObject& entry, Project project, Measured* m, QString* error) {
    SimulationResults res;
    if (metric == QLatin1String("k_step")) {
        project.settings.particlesPerBatch = 1000;
        project.settings.batches = 25;
        project.settings.inactiveBatches = 10;
        if (!run(project, &res, error)) return false;
        const int step = entry.value(QStringLiteral("step")).toInt();
        if (step < 0 || step >= static_cast<int>(res.kSteps.size())) {
            *error = QStringLiteral("no such time step");
            return false;
        }
        m->value = res.kSteps[step].kCombined.mean;
        m->sigma = res.kSteps[step].kCombined.stdev;
        return true;
    }
    if (metric == QLatin1String("k_combined")) {
        project.settings.particlesPerBatch = 3000;
        project.settings.batches = 80;
        project.settings.inactiveBatches = 20;
        if (!run(project, &res, error)) return false;
        m->value = res.kCombined.mean;
        m->sigma = res.kCombined.stdev;
        return true;
    }
    if (metric == QLatin1String("mo_half_life_h")) {
        std::vector<std::vector<double>> runs;
        double tLo = 0.0, tHi = 0.0;
        for (int seed = 1; seed <= 5; ++seed) {
            project.settings.seed = seed;
            if (!run(project, &res, error)) return false;
            for (const TallyResult& t : res.tallies) {
                if (t.def.name != QLatin1String("Mo-99 window")) continue;
                tLo = t.timeLo;
                tHi = t.timeHi;
                const std::size_t voxels = static_cast<std::size_t>(t.nx) * t.ny * t.nz;
                std::vector<double> layers;
                for (int l = 0; l < t.nt; ++l) {
                    double sum = 0.0;
                    for (std::size_t v = 0; v < voxels; ++v) sum += t.mean[static_cast<std::size_t>(l) * voxels + v];
                    layers.push_back(sum);
                }
                runs.push_back(layers);
            }
        }
        if (runs.size() != 5) {
            *error = QStringLiteral("Mo-99 window tally not found");
            return false;
        }
        const int n = static_cast<int>(runs[0].size());
        const double dt = (tHi - tLo) / n;
        double sw = 0, swx = 0, swy = 0, swxx = 0, swxy = 0;
        for (int l = 0; l < n; ++l) {
            double mean = 0.0;
            for (const auto& r : runs) mean += r[l] / runs.size();
            double var = 0.0;
            for (const auto& r : runs) var += (r[l] - mean) * (r[l] - mean) / (runs.size() - 1) / runs.size();
            const double x = tLo + (l + 0.5) * dt;
            const double y = std::log(mean);
            const double w = mean * mean / var;
            sw += w;
            swx += w * x;
            swy += w * y;
            swxx += w * x * x;
            swxy += w * x * y;
        }
        const double mx = swx / sw;
        const double sxx = swxx - sw * mx * mx;
        const double slope = (swxy - sw * mx * (swy / sw)) / sxx;
        const double half = std::log(2.0) / -slope;
        m->value = half / 3600.0;
        m->sigma = half / 3600.0 * (1.0 / std::sqrt(sxx)) / -slope;
        return true;
    }
    if (metric == QLatin1String("dose_point")) {
        project.settings.particlesPerBatch = 100000;
        project.settings.batches = 10;
        if (!run(project, &res, error)) return false;
        for (const TallyResult& t : res.tallies) {
            if (t.def.name != QLatin1String("Dose")) continue;
            m->value = tallyValue(t, 0.0, 0.0, 190.0);
            TallyResult sd = t;
            sd.mean = t.stdev;
            m->sigma = tallyValue(sd, 0.0, 0.0, 190.0);
            return true;
        }
        *error = QStringLiteral("dose tally not found");
        return false;
    }
    if (metric == QLatin1String("deposit_sum")) {
        project.settings.particlesPerBatch = 10000;
        project.settings.batches = 3;
        if (!run(project, &res, error)) return false;
        for (const TallyResult& t : res.tallies) {
            if (t.def.name != QLatin1String("Energy deposited")) continue;
            double sum = 0.0;
            for (double v : t.mean) sum += v;
            m->value = sum;
            m->sigma = 0.0;
            return true;
        }
        *error = QStringLiteral("heating tally not found");
        return false;
    }
    *error = QStringLiteral("unknown metric %1 for %2").arg(metric, id);
    return false;
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(keff);
    Q_INIT_RESOURCE(charged);
    Q_INIT_RESOURCE(decay);
    Q_INIT_RESOURCE(tutorials);
    if (argc < 2) {
        std::printf("usage: tutorial_solutions_test DATA_DIR [tutorial-id ...]\n");
        return 2;
    }
    check(NuclearLibrary::instance().load(QString::fromUtf8(argv[1])), "nuclear data library loads");
    QStringList only;
    for (int i = 2; i < argc; ++i) only << QString::fromUtf8(argv[i]);

    QStringList problems;
    const QList<Tutorial> all = bundledTutorials(&problems);
    check(problems.isEmpty(), "tutorial files are valid");
    for (const Tutorial& t : all) {
        if (!only.isEmpty() && !only.contains(t.id)) continue;
        const std::string name = t.id.toStdString();
        const QString path = t.startProject.isEmpty() ? t.solution : t.startProject;
        const QJsonObject proj = QJsonDocument::fromJson(readFile(path)).object();
        check(!proj.isEmpty(), name + ": solution file can be read from the resources");
        Project project = Project::fromJson(proj);
        const QJsonObject root = QJsonDocument::fromJson(readFile(QStringLiteral(":/tutorials/%1.json").arg(t.id))).object();
        const QJsonArray expected = root.value(QStringLiteral("expected")).toArray();
        check(!expected.isEmpty(), name + ": states expected values");

        for (const QJsonValue& ev : expected) {
            const QJsonObject e = ev.toObject();
            const QString metric = e.value(QStringLiteral("metric")).toString();
            Measured got;
            QString error;
            const bool ok = measure(t.id, metric, e, project, &got, &error);
            check(ok, name + ": reduced run for " + metric.toStdString() + (ok ? "" : " (" + error.toStdString() + ")"));
            if (!ok) continue;
            const double want = e.value(QStringLiteral("value")).toDouble();
            double sigma = std::hypot(e.value(QStringLiteral("sigma")).toDouble(), got.sigma);
            double allowed = 4.0 * sigma;
            if (metric == QLatin1String("deposit_sum")) allowed = 4.0 * e.value(QStringLiteral("sigma")).toDouble();
            char line[300];
            std::snprintf(line, sizeof line, "%s: %s run %.6g, stated %.6g, difference %.3g, allowed %.3g", name.c_str(), metric.toUtf8().constData(), got.value, want, got.value - want, allowed);
            check(std::abs(got.value - want) <= allowed, line);
        }
    }
    std::printf("TUTORIAL SOLUTIONS %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
