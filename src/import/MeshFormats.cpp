#include "import/GeometryImport.h"

#include <QFile>
#include <QFileInfo>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace keff::geometry_import {

namespace {

constexpr qint64 kMaxFileBytes = qint64(1) << 30;

bool readAll(const QString& path, QByteArray* data, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("The file could not be opened: %1").arg(file.errorString());
        return false;
    }
    if (file.size() > kMaxFileBytes) {
        *error = QStringLiteral("The file is larger than 1 GB.");
        return false;
    }
    *data = file.readAll();
    return true;
}

Vec3 upright(const Vec3& v, bool yUp) { return yUp ? Vec3{v.x, -v.z, v.y} : v; }

void addCorner(TriMesh& mesh, const Vec3& p) {
    mesh.indices.push_back(static_cast<std::uint32_t>(mesh.vertices.size()));
    mesh.vertices.push_back(p);
}

void triangulate(const std::vector<std::uint32_t>& face, TriMesh& mesh) {
    if (face.size() == 3) {
        mesh.indices.insert(mesh.indices.end(), face.begin(), face.end());
        return;
    }
    Vec3 normal;
    for (std::size_t i = 0; i < face.size(); ++i) normal += mesh.vertices[face[i]].cross(mesh.vertices[face[(i + 1) % face.size()]]);
    const Vec3 n = normal.normalized();
    std::vector<std::uint32_t> left = face;
    std::size_t guard = 0;
    std::size_t i = 0;
    while (left.size() > 3 && guard <= left.size()) {
        const std::size_t count = left.size();
        const std::uint32_t ia = left[(i + count - 1) % count], ib = left[i % count], ic = left[(i + 1) % count];
        const Vec3 a = mesh.vertices[ia], b = mesh.vertices[ib], c = mesh.vertices[ic];
        bool ear = (b - a).cross(c - b).dot(n) > 0.0;
        for (std::size_t k = 0; ear && k < count; ++k) {
            const std::uint32_t id = left[k];
            if (id == ia || id == ib || id == ic) continue;
            const Vec3 p = mesh.vertices[id];
            if ((b - a).cross(p - a).dot(n) >= 0.0 && (c - b).cross(p - b).dot(n) >= 0.0 && (a - c).cross(p - c).dot(n) >= 0.0) ear = false;
        }
        if (ear) {
            mesh.indices.insert(mesh.indices.end(), {ia, ib, ic});
            left.erase(left.begin() + static_cast<std::ptrdiff_t>(i % count));
            guard = 0;
        } else {
            ++i;
            ++guard;
        }
    }
    for (std::size_t k = 1; k + 1 < left.size(); ++k) mesh.indices.insert(mesh.indices.end(), {left[0], left[k], left[k + 1]});
}

}

bool readStl(const QString& path, const Options& options, Result* result, QString* error) {
    QByteArray data;
    if (!readAll(path, &data, error)) return false;
    const QString base = QFileInfo(path).completeBaseName();
    const double scale = options.centimetresPerUnit;
    quint32 count = 0;
    if (data.size() >= 84) count = qFromLittleEndian<quint32>(data.constData() + 80);
    const bool sized = data.size() >= 84 && data.size() == 84 + qint64(count) * 50;
    const bool ascii = !sized && data.left(512).trimmed().toLower().startsWith("solid");
    if (!ascii) {
        if (data.size() < 84 || data.size() < 84 + qint64(count) * 50) {
            *error = QStringLiteral("The STL file is truncated or damaged.");
            return false;
        }
        if (count > kMaxTriangles) {
            *error = QStringLiteral("The STL file has %1 triangles; the limit is %2.").arg(count).arg(kMaxTriangles);
            return false;
        }
        Solid solid{base, {}};
        const char* p = data.constData() + 84;
        for (quint32 t = 0; t < count; ++t, p += 50) {
            for (int c = 0; c < 3; ++c) {
                Vec3 v;
                for (int k = 0; k < 3; ++k) {
                    const quint32 bits = qFromLittleEndian<quint32>(p + 12 + c * 12 + k * 4);
                    float f;
                    std::memcpy(&f, &bits, sizeof f);
                    v[k] = f;
                }
                addCorner(solid.mesh, upright(v, options.yUp) * scale);
            }
        }
        result->solids.push_back(std::move(solid));
        return true;
    }
    Solid solid{base, {}};
    std::size_t triangles = 0;
    int corners = 0;
    for (const QByteArray& raw : data.split('\n')) {
        const QByteArray line = raw.simplified();
        if (line.startsWith("vertex ")) {
            const auto parts = line.split(' ');
            bool okx = false, oky = false, okz = false;
            const Vec3 v{parts.value(1).toDouble(&okx), parts.value(2).toDouble(&oky), parts.value(3).toDouble(&okz)};
            if (!okx || !oky || !okz) {
                *error = QStringLiteral("The STL file contains a vertex that cannot be read.");
                return false;
            }
            addCorner(solid.mesh, upright(v, options.yUp) * scale);
            ++corners;
        } else if (line.startsWith("endfacet")) {
            if (corners != 3) {
                *error = QStringLiteral("The STL file contains a facet without exactly three vertices.");
                return false;
            }
            corners = 0;
            if (++triangles > kMaxTriangles) {
                *error = QStringLiteral("The STL file has more than %1 triangles.").arg(kMaxTriangles);
                return false;
            }
        } else if (line == "solid" || line.startsWith("solid ")) {
            const QString name = QString::fromUtf8(line.mid(6)).trimmed();
            if (!name.isEmpty()) solid.name = name;
        } else if (line.startsWith("endsolid")) {
            if (!solid.mesh.empty()) result->solids.push_back(std::move(solid));
            solid = {base, {}};
        }
    }
    if (corners != 0) {
        *error = QStringLiteral("The STL file ends in the middle of a facet.");
        return false;
    }
    if (!solid.mesh.empty()) result->solids.push_back(std::move(solid));
    return true;
}

bool readObj(const QString& path, const Options& options, Result* result, QString* error) {
    QByteArray data;
    if (!readAll(path, &data, error)) return false;
    const QString base = QFileInfo(path).completeBaseName();
    std::vector<Vec3> vertices;
    struct Part {
        QString name;
        std::vector<std::vector<std::uint32_t>> faces;
    };
    std::vector<Part> parts{{base, {}}};
    std::size_t triangles = 0;
    QByteArray pending;
    for (const QByteArray& raw : data.split('\n')) {
        QByteArray line = raw.simplified();
        if (line.endsWith('\\')) {
            line.chop(1);
            pending += line + ' ';
            continue;
        }
        if (!pending.isEmpty()) {
            line = (pending + line).simplified();
            pending.clear();
        }
        if (line.startsWith("v ")) {
            const auto t = line.split(' ');
            bool okx = false, oky = false, okz = false;
            const Vec3 v{t.value(1).toDouble(&okx), t.value(2).toDouble(&oky), t.value(3).toDouble(&okz)};
            if (!okx || !oky || !okz) {
                *error = QStringLiteral("The OBJ file contains a vertex that cannot be read.");
                return false;
            }
            vertices.push_back(upright(v, options.yUp) * options.centimetresPerUnit);
        } else if (line.startsWith("f ")) {
            const auto t = line.split(' ');
            std::vector<std::uint32_t> face;
            for (int i = 1; i < t.size(); ++i) {
                bool ok = false;
                long long index = t[i].split('/').value(0).toLongLong(&ok);
                if (index < 0) index += static_cast<long long>(vertices.size()) + 1;
                if (!ok || index < 1 || index > static_cast<long long>(vertices.size())) {
                    *error = QStringLiteral("The OBJ file has a face that refers to a missing vertex.");
                    return false;
                }
                face.push_back(static_cast<std::uint32_t>(index - 1));
            }
            if (face.size() < 3) continue;
            if (face.size() > 10000 || (triangles += face.size() - 2) > kMaxTriangles) {
                *error = QStringLiteral("The OBJ file has too many triangles or too large a face.");
                return false;
            }
            parts.back().faces.push_back(std::move(face));
        } else if (line.startsWith("o ") || line.startsWith("g ")) {
            const QString name = QString::fromUtf8(line.mid(2)).trimmed();
            if (parts.back().faces.empty()) parts.back().name = name.isEmpty() ? base : name;
            else parts.push_back({name.isEmpty() ? base : name, {}});
        }
    }
    std::vector<Part> merged;
    for (Part& p : parts) {
        auto it = std::find_if(merged.begin(), merged.end(), [&](const Part& m) { return m.name == p.name; });
        if (it == merged.end()) merged.push_back(std::move(p));
        else it->faces.insert(it->faces.end(), p.faces.begin(), p.faces.end());
    }
    for (const Part& part : merged) {
        if (part.faces.empty()) continue;
        Solid solid{part.name, {}};
        std::vector<long long> remap(vertices.size(), -1);
        for (const auto& face : part.faces) {
            std::vector<std::uint32_t> local;
            for (const std::uint32_t v : face) {
                if (remap[v] < 0) {
                    remap[v] = static_cast<long long>(solid.mesh.vertices.size());
                    solid.mesh.vertices.push_back(vertices[v]);
                }
                local.push_back(static_cast<std::uint32_t>(remap[v]));
            }
            triangulate(local, solid.mesh);
        }
        result->solids.push_back(std::move(solid));
    }
    return true;
}

}
