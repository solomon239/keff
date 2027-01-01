#include <QApplication>
#include <QFileOpenEvent>
#include <QObject>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QMessageBox>
#include <QSurfaceFormat>

#include "app/CrashHandler.h"
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"

namespace {
class FileOpenFilter : public QObject {
public:
    explicit FileOpenFilter(keff::MainWindow** window) : window_(window) {}
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::FileOpen) {
            const QString path = static_cast<QFileOpenEvent*>(event)->file();
            if (!path.isEmpty()) {
                if (*window_) (*window_)->openPath(path);
                else pending_ << path;
            }
            return true;
        }
        return QObject::eventFilter(watched, event);
    }
    QStringList takePending() { QStringList p; p.swap(pending_); return p; }
private:
    keff::MainWindow** window_;
    QStringList pending_;
};
}

int main(int argc, char** argv) {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    format.setSamples(4);
    QSurfaceFormat::setDefaultFormat(format);

    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("KEFF"));
    QApplication::setApplicationName(QStringLiteral("KEFF"));
    QApplication::setApplicationVersion(QStringLiteral("0.6.0"));
#ifdef Q_OS_LINUX
    QGuiApplication::setDesktopFileName(QStringLiteral("keff"));
#endif
    keff::theme::apply(app);
    keff::crash::install();
#ifdef Q_OS_WIN
    CreateMutexW(nullptr, FALSE, L"KEFF_RUNNING");
#endif
    keff::NuclearLibrary::instance().autoDetect();

    keff::MainWindow* windowPtr = nullptr;
    FileOpenFilter fileOpenFilter(&windowPtr);
    app.installEventFilter(&fileOpenFilter);
    keff::MainWindow window;
    windowPtr = &window;
    window.showMaximized();
    const QString crashed = keff::crash::takePendingReport();
    if (!crashed.isEmpty())
        QMessageBox::warning(&window, QStringLiteral("KEFF terminated unexpectedly"),
                             QStringLiteral("The previous session terminated abnormally. A report was written to:\n%1\n\nInclude this report when reporting the problem.").arg(crashed));
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg.startsWith(QLatin1String("-psn_"))) continue;
        window.openPath(arg);
    }
    for (const QString& path : fileOpenFilter.takePending()) window.openPath(path);
    return app.exec();
}
