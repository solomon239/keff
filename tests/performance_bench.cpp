#include <QCoreApplication>
#include <cstdio>
#include <memory>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "data/NuclearLibrary.h"
#include "verification_models.h"
#include "transport/Simulation.h"

using namespace keff;
using namespace keff::transport;

namespace {

void run(const char* label, const Project& project, int threads, int treeMinimum) {
#ifdef _OPENMP
    omp_set_num_threads(threads);
#endif
    QString error;
    QStringList warnings;
    auto model = TransportModel::build(project, TransportOptions{}, &error, &warnings, nullptr);
    if (!model) {
        std::printf("%s model error: %s\n", label, error.toUtf8().constData());
        return;
    }
    model->buildCellTrees(treeMinimum);
    const SimulationResults r = runSimulation(project, *model, RunCallbacks{});
    if (!r.ok) {
        std::printf("%s run error: %s\n", label, r.error.toUtf8().constData());
        return;
    }
    std::printf("%-24s cells %4zu threads %d tree %-3s %9.0f histories/s  %6.2f s  k %.10f leak %.10f lost %lld\n", label, model->cells.size(), threads,
                model->cellTrees.empty() ? "off" : "on", r.totalHistories / r.seconds, r.seconds, r.kCombined.mean, r.leakage.mean, r.lostParticles);
    std::fflush(stdout);
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        std::printf("usage: performance_bench DATA_DIR [godiva|lattice|all] [scale]\n");
        return 2;
    }
    if (!NuclearLibrary::instance().load(QString::fromUtf8(argv[1]))) return 1;
    const QString which = argc > 2 ? QString::fromUtf8(argv[2]) : QStringLiteral("all");
    const double scale = argc > 3 ? QString::fromUtf8(argv[3]).toDouble() : 1.0;
    const long long particles = static_cast<long long>(10000 * scale);
    int maximum = 1;
#ifdef _OPENMP
    maximum = omp_get_max_threads();
#endif
    if (which == "all" || which == "godiva")
        for (int t = 1; t <= maximum; ++t) run("godiva", verification::godiva(particles * 2, 30, 5), t, 12);
    if (which == "all" || which == "lattice") {
        const int sizes[4][3] = {{2, 2, 3}, {4, 4, 3}, {8, 8, 3}, {10, 10, 6}};
        for (const auto& s : sizes) {
            const Project p = verification::lattice(s[0], s[1], s[2], particles / 2, 15, 5);
            run("lattice", p, 1, 1000000);
            run("lattice", p, 1, 0);
            for (int t = 2; t <= maximum; ++t) run("lattice", p, t, 0);
        }
    }
    return 0;
}
