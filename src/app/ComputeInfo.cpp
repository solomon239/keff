#include "app/ComputeInfo.h"

#include <QFile>
#include <QSysInfo>
#include <QThread>

#ifdef _OPENMP
#include <omp.h>
#endif

namespace keff {

ComputeInfo ComputeInfo::detect() {
    ComputeInfo info;
    info.threads = QThread::idealThreadCount();
#ifdef _OPENMP
    info.threads = std::max(1, omp_get_max_threads());
#endif
    QString cpu = qEnvironmentVariable("PROCESSOR_IDENTIFIER");
#ifdef Q_OS_LINUX
    QFile f(QStringLiteral("/proc/cpuinfo"));
    if (f.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : f.readAll().split('\n')) {
            if (line.startsWith("model name")) {
                cpu = QString::fromUtf8(line.mid(line.indexOf(':') + 1)).trimmed();
                break;
            }
        }
    }
#endif
    if (cpu.isEmpty()) cpu = QSysInfo::currentCpuArchitecture();
    info.processor = cpu;
    info.deviceName = QStringLiteral("CPU");
    info.gpuAvailable = false;
    info.gpuNote = QStringLiteral("No GPU transport backend is included in this version, so simulations run on the CPU.");
    return info;
}

}
