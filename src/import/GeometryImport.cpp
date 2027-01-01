#include "import/GeometryImport.h"

#include <QFileInfo>
#include <cmath>
#include <new>

namespace keff::geometry_import {

QStringList suffixes() {
    return {QStringLiteral("step"), QStringLiteral("stp"), QStringLiteral("iges"), QStringLiteral("igs"), QStringLiteral("brep"),
            QStringLiteral("brp"),  QStringLiteral("stl"), QStringLiteral("3mf"),  QStringLiteral("obj"), QStringLiteral("gltf"),
            QStringLiteral("glb")};
}

bool isSupported(const QString& path) { return suffixes().contains(QFileInfo(path).suffix().toLower()); }

bool isCad(const QString& s) { return s == "step" || s == "stp" || s == "iges" || s == "igs" || s == "brep" || s == "brp"; }

bool needsUnit(const QString& s) { return s == "stl" || s == "obj" || s == "brep" || s == "brp"; }

bool offersUpAxis(const QString& s) { return s == "stl" || s == "obj"; }

QString fileFilter() {
    return QStringLiteral(
        "3D geometry (*.step *.stp *.iges *.igs *.brep *.brp *.stl *.3mf *.obj *.gltf *.glb);;"
        "STEP (*.step *.stp);;IGES (*.iges *.igs);;OpenCASCADE BREP (*.brep *.brp);;STL (*.stl);;3MF (*.3mf);;"
        "Wavefront OBJ (*.obj);;glTF (*.gltf *.glb)");
}

namespace {

bool finite(const TriMesh& mesh) {
    for (const Vec3& v : mesh.vertices)
        for (int k = 0; k < 3; ++k)
            if (!std::isfinite(v[k]) || std::abs(v[k]) > 1e7) return false;
    return true;
}

void toSolids(Result& result) {
    std::vector<Solid> parts = std::move(result.solids);
    result.solids.clear();
    bool anyOpen = false;
    TriMesh all;
    for (Solid& part : parts) {
        all.append(part.mesh);
        part.mesh = trimesh::prepare(std::move(part.mesh));
        if (!part.mesh.empty() && !trimesh::isClosed(part.mesh)) anyOpen = true;
    }
    if (anyOpen && parts.size() > 1) {
        TriMesh joined = trimesh::prepare(std::move(all));
        if (trimesh::isClosed(joined)) {
            const QString name = parts.front().name;
            parts.clear();
            parts.push_back({name, std::move(joined)});
            result.warnings << QStringLiteral("The named parts of this file are open surfaces that close only together, so they were joined.");
        }
    }
    int open = 0;
    for (Solid& part : parts) {
        if (part.mesh.empty()) continue;
        if (!trimesh::isClosed(part.mesh)) {
            ++open;
            result.solids.push_back(std::move(part));
            continue;
        }
        std::vector<TriMesh> pieces = trimesh::splitSolids(part.mesh);
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            const QString name = pieces.size() == 1 ? part.name : QStringLiteral("%1 [%2]").arg(part.name).arg(i + 1);
            result.solids.push_back({name, std::move(pieces[i])});
        }
    }
    if (open > 0)
        result.warnings << QStringLiteral("%1 part(s) are not watertight. These parts are displayed; the model cannot be run until they have been repaired or deleted.").arg(open);
}

}

bool read(const QString& path, const Options& options, Result* result, QString* error) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    QString problem;
    bool ok = false;
    *result = {};
    try {
        if (suffix == "stl") ok = readStl(path, options, result, &problem);
        else if (suffix == "obj") ok = readObj(path, options, result, &problem);
        else if (suffix == "gltf" || suffix == "glb") ok = readGltf(path, result, &problem);
        else if (suffix == "3mf") ok = read3mf(path, result, &problem);
        else if (isCad(suffix)) ok = readCad(path, options, result, &problem);
        else problem = QStringLiteral("The file type .%1 cannot be imported.").arg(suffix);
        if (ok) {
            std::size_t triangles = 0;
            for (const Solid& s : result->solids) {
                triangles += s.mesh.triangleCount();
                if (!finite(s.mesh)) {
                    problem = QStringLiteral("The file contains coordinates that are not finite or are larger than 100 km.");
                    ok = false;
                }
            }
            if (ok && triangles > kMaxTriangles) {
                problem = QStringLiteral("The geometry has %1 triangles; the limit is %2. Simplify it or choose a coarser tessellation.").arg(triangles).arg(kMaxTriangles);
                ok = false;
            }
        }
        if (ok) {
            toSolids(*result);
            if (result->solids.empty()) {
                problem = QStringLiteral("The file contains no surfaces or solids.");
                ok = false;
            }
        }
    } catch (const std::bad_alloc&) {
        problem = QStringLiteral("There is not enough memory to import this file.");
        ok = false;
    }
    if (!ok && error) *error = problem;
    return ok;
}

}
