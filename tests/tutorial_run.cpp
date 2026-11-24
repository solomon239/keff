#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/ResultsIO.h"
#include "transport/Simulation.h"
#include "transport/TransportModel.h"

using namespace keff;
using namespace keff::transport;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(keff);
    Q_INIT_RESOURCE(charged);
    Q_INIT_RESOURCE(decay);
    if (argc < 4) {
        std::printf("usage: tutorial_run DATA_DIR PROJECT.kfs OUT.kfr [particles=N] [batches=N] [inactive=N] [seed=N] [steps=N]\n");
        return 2;
    }
    if (!NuclearLibrary::instance().load(QString::fromUtf8(argv[1]))) {
        std::printf("library failed to load\n");
        return 1;
    }
    QFile f(QString::fromUtf8(argv[2]));
    if (!f.open(QIODevice::ReadOnly)) {
        std::printf("cannot read project\n");
        return 1;
    }
    Project project = Project::fromJson(QJsonDocument::fromJson(f.readAll()).object());
    for (int i = 4; i < argc; ++i) {
        if (std::strcmp(argv[i], "materials") == 0) continue;
        const char* eq = std::strchr(argv[i], '=');
        if (!eq) continue;
        const std::string key(argv[i], eq - argv[i]);
        const double v = std::atof(eq + 1);
        if (key == "particles") project.settings.particlesPerBatch = static_cast<long long>(v);
        if (key == "batches") project.settings.batches = static_cast<int>(v);
        if (key == "inactive") project.settings.inactiveBatches = static_cast<int>(v);
        if (key == "seed") project.settings.seed = static_cast<int>(v);
        if (key == "steps") project.settings.timeSteps = static_cast<int>(v);
    }
    if (argc > 4 && std::strcmp(argv[4], "materials") == 0) {
        QJsonArray list;
        auto add = [&](const QString& name, const Material& m) {
            const ResolvedMaterial r = resolveMaterial(m);
            QJsonArray nuc;
            for (const ResolvedNuclide& n : r.nuclides) nuc.append(QJsonObject{{"name", n.name}, {"ao", n.atomFraction}});
            QJsonObject thermal;
            for (const ThermalAssignment& t : m.thermal) thermal[t.nuclide] = t.table;
            list.append(QJsonObject{{"name", name}, {"atomDensity", r.atomDensity}, {"nuclides", nuc}, {"thermal", thermal}});
        };
        add(QStringLiteral("background"), project.background);
        for (const Body& b : project.bodies) {
            if (b.kind == BodyKind::Primitive) add(b.name, b.material);
            for (const Body& c : b.children)
                if (!c.material.hole) add(c.name, c.material);
            if (b.kind == BodyKind::Group) add(b.name, b.material);
        }
        std::printf("%s\n", QJsonDocument(list).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    QString error;
    QStringList warnings;
    auto model = TransportModel::build(project, TransportOptions{}, &error, &warnings, nullptr);
    if (!model) {
        std::printf("build error: %s\n", error.toUtf8().constData());
        return 1;
    }
    RunCallbacks cb;
    const SimulationResults res = runSimulation(project, *model, cb);
    if (!res.ok) {
        std::printf("run error: %s\n", res.error.toUtf8().constData());
        return 1;
    }
    QString saveError;
    saveResults(QString::fromUtf8(argv[3]), res, &saveError);
    QJsonObject out;
    out["title"] = res.title;
    out["seconds"] = res.seconds;
    out["histories"] = static_cast<double>(res.totalHistories);
    out["lost"] = static_cast<double>(res.lostParticles);
    auto est = [](const Estimate& e) { return QJsonArray{e.mean, e.stdev}; };
    out["kCombined"] = est(res.kCombined);
    out["kCollision"] = est(res.kCollision);
    out["kAbsorption"] = est(res.kAbsorption);
    out["kTracklength"] = est(res.kTracklength);
    out["leakage"] = est(res.leakage);
    out["deposited"] = est(res.depositedEnergy);
    QJsonArray steps;
    for (const StepEstimate& s : res.kSteps) steps.append(QJsonObject{{"time", s.time}, {"k", s.kCombined.mean}, {"sigma", s.kCombined.stdev}});
    out["steps"] = steps;
    QJsonArray entropy;
    QJsonArray running;
    QJsonArray active;
    for (const BatchRecord& b : res.history) {
        entropy.append(b.entropy);
        running.append(b.kRunning);
        active.append(b.active);
    }
    out["entropy"] = entropy;
    out["kRunning"] = running;
    out["active"] = active;
    out["inactive"] = res.inactive;
    QJsonArray tallies;
    for (const TallyResult& t : res.tallies) {
        double sum = 0.0;
        double var = 0.0;
        for (std::size_t i = 0; i < t.mean.size(); ++i) {
            sum += t.mean[i];
            var += t.stdev[i] * t.stdev[i];
        }
        tallies.append(QJsonObject{{"name", t.def.name}, {"particle", t.particle}, {"nt", t.nt}, {"sum", sum}, {"sigmaQuad", std::sqrt(var)}, {"n", static_cast<double>(t.mean.size())}});
    }
    out["tallies"] = tallies;
    QJsonArray warn;
    for (const QString& w : warnings) warn.append(w);
    for (const QString& w : res.warnings) warn.append(w);
    out["warnings"] = warn;
    std::printf("%s\n", QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
    return 0;
}
