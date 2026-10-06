#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cstdio>
#include <stdexcept>

#include "app/CrashHandler.h"
#include "app/HelpDialog.h"
#include "app/RunLog.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-84s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

QString readAll(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(f.readAll()) : QString();
}

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationVersion("9.9.9");
    if (argc > 1 && QString(argv[1]) == "--throw") {
        crash::install();
        throw std::runtime_error("deliberate test failure 42");
    }
    if (argc > 1 && QString(argv[1]) == "--segv") {
        crash::install();
        volatile int* p = nullptr;
        *p = 1;
        return 0;
    }

    for (const QString mode : {QStringLiteral("--throw"), QStringLiteral("--segv")}) {
        QTemporaryDir dir;
        qputenv("KEFF_APPDATA", dir.path().toUtf8());
        QProcess child;
        child.setProcessEnvironment(QProcessEnvironment::systemEnvironment());
        child.start(QCoreApplication::applicationFilePath(), {mode});
        child.waitForFinished(20000);
        check(child.exitStatus() == QProcess::CrashExit || child.exitCode() != 0, mode == "--throw" ? "an unhandled exception ends the process" : "a null write ends the process");
        const QStringList logs = QDir(crash::logDirectory()).entryList({"crash-*.log"}, QDir::Files);
        check(logs.size() == 1, "one crash report is written under the application data logs folder");
        const QString text = logs.isEmpty() ? QString() : readAll(QDir(crash::logDirectory()).filePath(logs[0]));
        check(text.contains("KEFF crash report") && text.contains("version: 9.9.9"), "the report names the application and version");
        if (mode == "--throw") check(text.contains("deliberate test failure 42") && text.contains("std::terminate"), "the report carries the exception message");
        else check(text.contains("SIGSEGV"), "the report names the signal");
#if defined(__GLIBC__)
        check(text.contains("backtrace:") && text.count('\n') > 6, "the report has a backtrace");
#endif
        const QString pending = crash::takePendingReport();
        check(!pending.isEmpty() && QFileInfo(pending).fileName() == (logs.isEmpty() ? QString() : logs[0]), "the next start finds the pending report");
        check(crash::takePendingReport().isEmpty(), "the pending marker is consumed so the message shows once");
    }

    QTemporaryDir dir;
    qputenv("KEFF_APPDATA", dir.path().toUtf8());
    Project project;
    project.title = "Log test";
    project.mode = SimMode::Eigenvalue;
    project.settings.particlesPerBatch = 1234;
    project.lengthUnit = LengthUnit::Inch;
    transport::SimulationResults results;
    results.ok = true;
    results.mode = SimMode::Eigenvalue;
    results.kCombined = {1.00021, 0.00092};
    results.totalHistories = 640000;
    results.seconds = 4.9;
    results.warnings << "example warning";
    const QString path = runlog::write(project, results, "/data/lib/cross_sections.xml");
    const QString text = readAll(path);
    check(!path.isEmpty() && text.contains("project: Log test") && text.contains("particles per batch: 1234"), "a run log records the project and settings");
    check(text.contains("k-effective (combined): 1.00021 +- 0.00092") && text.contains("histories: 640000"), "a run log records the result");
    check(text.contains("length unit: in") && text.contains("warning: example warning") && text.contains("/data/lib/cross_sections.xml"), "a run log records unit, warnings and library");
    check(runlog::recent(5).size() == 1, "the recent run logs are listed");

    const auto topics = HelpDialog::topics();
    bool modes = false;
    int setup = 0;
    for (const auto& t : topics) {
        if (t.title.startsWith("Setup: ")) ++setup;
        if (t.title == "Steady State mode" || t.title == "Eigenvalue mode" || t.title == "Transient mode") modes = true;
        if (t.html.size() < 100) modes = false;
    }
    check(modes && setup == 4, "help covers the three modes and the four Setup sections");

    std::printf(failures == 0 ? "INTERFACE CRASH PASSED\n" : "INTERFACE CRASH FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
