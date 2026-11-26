#include <QApplication>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QMessageBox>
#include <QSurfaceFormat>

#include "app/CrashHandler.h"
#include "app/MainWindow.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"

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
    QApplication::setApplicationVersion(QStringLiteral("0.5.1"));
    keff::theme::apply(app);
    keff::crash::install();
#ifdef Q_OS_WIN
    CreateMutexW(nullptr, FALSE, L"KEFF_RUNNING");
#endif
    keff::NuclearLibrary::instance().autoDetect();

    keff::MainWindow window;
    window.showMaximized();
    const QString crashed = keff::crash::takePendingReport();
    if (!crashed.isEmpty())
        QMessageBox::warning(&window, QStringLiteral("KEFF terminated unexpectedly"),
                             QStringLiteral("The previous session terminated abnormally. A report was written to:\n%1\n\nInclude this report when reporting the problem.").arg(crashed));
    for (int i = 1; i < argc; ++i) window.openPath(QString::fromLocal8Bit(argv[i]));
    return app.exec();
}
