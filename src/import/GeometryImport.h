#pragma once

#include <QString>
#include <QStringList>
#include <vector>

#include "geometry/TriMesh.h"

namespace keff::geometry_import {

struct Options {
    double centimetresPerUnit = 0.1;
    bool yUp = false;
    int quality = 1;
};

struct Solid {
    QString name;
    TriMesh mesh;
};

struct Result {
    std::vector<Solid> solids;
    QStringList warnings;
};

constexpr std::size_t kMaxTriangles = 2000000;

QStringList suffixes();
bool isSupported(const QString& path);
bool needsUnit(const QString& suffix);
bool offersUpAxis(const QString& suffix);
bool isCad(const QString& suffix);
QString fileFilter();

bool read(const QString& path, const Options& options, Result* result, QString* error);

bool readStl(const QString& path, const Options& options, Result* result, QString* error);
bool readObj(const QString& path, const Options& options, Result* result, QString* error);
bool readGltf(const QString& path, Result* result, QString* error);
bool read3mf(const QString& path, Result* result, QString* error);
bool readCad(const QString& path, const Options& options, Result* result, QString* error);

}
