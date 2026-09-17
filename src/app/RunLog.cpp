#include "app/RunLog.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTextStream>

#include "app/CrashHandler.h"

namespace keff::runlog {

QString write(const Project& project, const transport::SimulationResults& r, const QString& libraryPath) {
    const QString dir = crash::logDirectory();
    QDir().mkpath(dir);
    const QDateTime now = QDateTime::currentDateTime();
    QString path = QDir(dir).filePath(QStringLiteral("run-%1.log").arg(now.toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"))));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return {};
    QTextStream out(&file);
    out << "KEFF run log\n";
    out << "finished: " << now.toString(Qt::ISODate) << "\n";
    out << "project: " << project.title << "\n";
    out << "mode: " << modeName(project.mode) << "\n";
    out << "length unit: " << units::key(project.lengthUnit) << " (files store cm)\n";
    out << "nuclear data: " << (libraryPath.isEmpty() ? QStringLiteral("not loaded") : libraryPath) << "\n";
    out << "particles per batch: " << project.settings.particlesPerBatch << "\n";
    out << "batches: " << project.settings.batches << " (inactive " << project.settings.inactiveBatches << ")\n";
    out << "seed: " << project.settings.seed << "\n";
    out << "bodies: " << project.bodies.size() << ", results: " << project.tallies.size() << "\n";
    out << "status: " << (r.ok ? "completed" : (r.cancelled ? "cancelled" : "failed")) << "\n";
    if (!r.error.isEmpty()) out << "error: " << r.error << "\n";
    out << "wall time (s): " << r.seconds << ", threads: " << r.threads << "\n";
    out << "histories: " << r.totalHistories << ", lost particles: " << r.lostParticles << "\n";
    if (r.ok && project.mode == SimMode::Eigenvalue) out << "k-effective (combined): " << r.kCombined.mean << " +- " << r.kCombined.stdev << "\n";
    for (const QString& w : r.warnings) out << "warning: " << w << "\n";
    return path;
}

QStringList recent(int count) {
    QDir dir(crash::logDirectory());
    const QStringList names = dir.entryList({QStringLiteral("run-*.log")}, QDir::Files, QDir::Name | QDir::Reversed);
    QStringList list;
    for (int i = 0; i < names.size() && i < count; ++i) list << dir.filePath(names[i]);
    return list;
}

}
