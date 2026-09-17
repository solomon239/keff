#include "app/CrashHandler.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <exception>

#if defined(__GLIBC__)
#include <execinfo.h>
#include <unistd.h>
#endif

namespace keff::crash {

namespace {

char gLogPath[1024] = {0};
char gMarkerPath[1024] = {0};
char gVersion[64] = {0};
volatile std::sig_atomic_t gInside = 0;

void copyPath(char* target, const QString& path) {
    const QByteArray bytes = QDir::toNativeSeparators(path).toLocal8Bit();
    std::strncpy(target, bytes.constData(), 1023);
    target[1023] = 0;
}

void writeText(std::FILE* file, const char* text) { std::fputs(text, file); }

void report(const char* reason, const char* detail) {
    if (gInside) return;
    gInside = 1;
    if (!gLogPath[0]) return;
    std::FILE* file = std::fopen(gLogPath, "w");
    if (!file) return;
    writeText(file, "KEFF crash report\n");
    std::fprintf(file, "version: %s\n", gVersion);
    std::fprintf(file, "time (unix seconds): %lld\n", static_cast<long long>(std::time(nullptr)));
    std::fprintf(file, "reason: %s\n", reason);
    if (detail && detail[0]) std::fprintf(file, "detail: %s\n", detail);
#if defined(__GLIBC__)
    void* frames[64];
    const int n = backtrace(frames, 64);
    writeText(file, "backtrace:\n");
    std::fflush(file);
    backtrace_symbols_fd(frames, n, fileno(file));
#endif
    std::fclose(file);
    std::FILE* marker = std::fopen(gMarkerPath, "w");
    if (marker) {
        std::fputs(gLogPath, marker);
        std::fclose(marker);
    }
}

void onSignal(int sig) {
    const char* name = sig == SIGSEGV ? "SIGSEGV (invalid memory access)" : sig == SIGABRT ? "SIGABRT (abort)" : sig == SIGFPE ? "SIGFPE (arithmetic error)" : sig == SIGILL ? "SIGILL (illegal instruction)" : "signal";
    report(name, nullptr);
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

void onTerminate() {
    char detail[512] = {0};
    try {
        const std::exception_ptr current = std::current_exception();
        if (current) std::rethrow_exception(current);
    } catch (const std::exception& e) {
        std::strncpy(detail, e.what(), sizeof(detail) - 1);
    } catch (...) {
        std::strncpy(detail, "unknown exception type", sizeof(detail) - 1);
    }
    report("std::terminate (unhandled exception)", detail);
    std::signal(SIGABRT, SIG_DFL);
    std::abort();
}

}

QString logDirectory() {
    const QString override = qEnvironmentVariable("KEFF_APPDATA");
    const QString base = override.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : override;
    return QDir(base).filePath(QStringLiteral("logs"));
}

void install() {
    const QString dir = logDirectory();
    QDir().mkpath(dir);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    copyPath(gLogPath, QDir(dir).filePath(QStringLiteral("crash-%1.log").arg(stamp)));
    copyPath(gMarkerPath, QDir(dir).filePath(QStringLiteral("crash.pending")));
    const QByteArray version = QCoreApplication::applicationVersion().toLatin1();
    std::strncpy(gVersion, version.constData(), sizeof(gVersion) - 1);
    std::set_terminate(onTerminate);
    std::signal(SIGSEGV, onSignal);
    std::signal(SIGABRT, onSignal);
    std::signal(SIGFPE, onSignal);
    std::signal(SIGILL, onSignal);
}

QString takePendingReport() {
    const QString marker = QDir(logDirectory()).filePath(QStringLiteral("crash.pending"));
    QFile file(marker);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) return {};
    const QString path = QString::fromLocal8Bit(file.readAll()).trimmed();
    file.close();
    QFile::remove(marker);
    return path;
}

void writeReportForTest(const QString& reason) {
    const QByteArray bytes = reason.toLocal8Bit();
    report(bytes.constData(), nullptr);
    gInside = 0;
}

}
