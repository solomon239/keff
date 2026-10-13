#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <cstdio>
#include <vector>

#include "verification_common.h"

using namespace keff;
using namespace keff::transport;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 4) {
        std::printf("usage: verification_case DATA_DIR PROJECT.kfs RUNS\n");
        return 2;
    }
    if (!NuclearLibrary::instance().load(QString::fromUtf8(argv[1]))) {
        std::printf("library failed to load\n");
        return 1;
    }
    QJsonObject out;
    QString error;
    if (!verification::runCase(QString::fromUtf8(argv[2]), QString::fromUtf8(argv[3]).toInt(), &out, &error)) {
        std::printf("error: %s\n", error.toUtf8().constData());
        return 1;
    }
    std::printf("%s\n", QJsonDocument(out).toJson(QJsonDocument::Compact).constData());
    return 0;
}
