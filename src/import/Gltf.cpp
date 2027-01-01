#include "import/GeometryImport.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QtEndian>
#include <cmath>
#include <cstring>

namespace keff::geometry_import {

namespace {

constexpr qint64 kMaxFileBytes = qint64(1) << 30;

struct Gltf {
    QJsonObject root;
    std::vector<QByteArray> buffers;
    QString error;

    bool fail(const QString& message) {
        if (error.isEmpty()) error = message;
        return false;
    }

    const char* view(int viewIndex, qint64 offset, qint64 count, qint64 elementSize, qint64* stride) {
        const QJsonArray views = root.value("bufferViews").toArray();
        if (viewIndex < 0 || viewIndex >= views.size()) return nullptr;
        const QJsonObject v = views[viewIndex].toObject();
        const int buffer = v.value("buffer").toInt(-1);
        if (buffer < 0 || buffer >= static_cast<int>(buffers.size())) return nullptr;
        const qint64 start = v.value("byteOffset").toInteger() + offset;
        const qint64 length = v.value("byteLength").toInteger();
        *stride = v.value("byteStride").toInteger(elementSize);
        if (start < 0 || offset < 0 || count < 0 || *stride < elementSize || *stride > 4096) return nullptr;
        if (count > 0) {
            const qint64 need = (count - 1) * *stride + elementSize;
            if (need > length - offset || start + need > buffers[std::size_t(buffer)].size()) return nullptr;
        }
        return buffers[std::size_t(buffer)].constData() + start;
    }
};

quint32 readIndex(const char* p, int type) {
    if (type == 5121) return static_cast<quint8>(*p);
    if (type == 5123) return qFromLittleEndian<quint16>(p);
    return qFromLittleEndian<quint32>(p);
}

int indexSize(int type) { return type == 5121 ? 1 : (type == 5123 ? 2 : (type == 5125 ? 4 : 0)); }

bool positions(Gltf& g, int accessor, std::vector<Vec3>& out) {
    const QJsonArray accessors = g.root.value("accessors").toArray();
    if (accessor < 0 || accessor >= accessors.size()) return g.fail(QStringLiteral("A mesh refers to a missing accessor."));
    const QJsonObject a = accessors[accessor].toObject();
    const qint64 count = a.value("count").toInteger();
    if (a.value("componentType").toInt() != 5126 || a.value("type").toString() != "VEC3")
        return g.fail(QStringLiteral("Vertex positions are not 32-bit floating point (quantised or compressed meshes are not supported)."));
    if (count < 0 || count > qint64(kMaxTriangles) * 3) return g.fail(QStringLiteral("A mesh has too many vertices."));
    out.assign(static_cast<std::size_t>(count), Vec3{});
    const auto read = [](const char* p) {
        Vec3 v;
        for (int k = 0; k < 3; ++k) {
            const quint32 bits = qFromLittleEndian<quint32>(p + 4 * k);
            float f;
            std::memcpy(&f, &bits, sizeof f);
            v[k] = f;
        }
        return v;
    };
    if (a.contains("bufferView")) {
        qint64 stride = 0;
        const char* data = g.view(a.value("bufferView").toInt(-1), a.value("byteOffset").toInteger(), count, 12, &stride);
        if (!data) return g.fail(QStringLiteral("A vertex buffer is out of range."));
        for (qint64 i = 0; i < count; ++i) out[std::size_t(i)] = read(data + i * stride);
    }
    if (a.contains("sparse")) {
        const QJsonObject s = a.value("sparse").toObject();
        const qint64 n = s.value("count").toInteger();
        const QJsonObject si = s.value("indices").toObject();
        const QJsonObject sv = s.value("values").toObject();
        const int type = si.value("componentType").toInt();
        if (n < 0 || n > count || indexSize(type) == 0) return g.fail(QStringLiteral("A sparse accessor is invalid."));
        qint64 is = 0, vs = 0;
        const char* id = g.view(si.value("bufferView").toInt(-1), si.value("byteOffset").toInteger(), n, indexSize(type), &is);
        const char* vd = g.view(sv.value("bufferView").toInt(-1), sv.value("byteOffset").toInteger(), n, 12, &vs);
        if (!id || !vd) return g.fail(QStringLiteral("A sparse accessor is out of range."));
        for (qint64 i = 0; i < n; ++i) {
            const quint32 target = readIndex(id + i * is, type);
            if (target >= static_cast<quint32>(count)) return g.fail(QStringLiteral("A sparse accessor is out of range."));
            out[target] = read(vd + i * vs);
        }
    }
    return true;
}

bool indices(Gltf& g, int accessor, std::vector<quint32>& out) {
    const QJsonArray accessors = g.root.value("accessors").toArray();
    if (accessor < 0 || accessor >= accessors.size()) return g.fail(QStringLiteral("A mesh refers to a missing accessor."));
    const QJsonObject a = accessors[accessor].toObject();
    const qint64 count = a.value("count").toInteger();
    const int type = a.value("componentType").toInt();
    if (indexSize(type) == 0 || count < 0 || count > qint64(kMaxTriangles) * 3 || a.contains("sparse"))
        return g.fail(QStringLiteral("A triangle index list is invalid or too large."));
    qint64 stride = 0;
    const char* data = g.view(a.value("bufferView").toInt(-1), a.value("byteOffset").toInteger(), count, indexSize(type), &stride);
    if (!data) return g.fail(QStringLiteral("An index buffer is out of range."));
    out.resize(static_cast<std::size_t>(count));
    for (qint64 i = 0; i < count; ++i) out[std::size_t(i)] = readIndex(data + i * stride, type);
    return true;
}

Affine nodeAffine(const QJsonObject& node) {
    Affine t;
    const QJsonArray m = node.value("matrix").toArray();
    if (m.size() == 16) {
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) t.linear.m[r][c] = m[c * 4 + r].toDouble();
            t.translation[r] = m[12 + r].toDouble();
        }
        return t;
    }
    const QJsonArray q = node.value("rotation").toArray();
    const QJsonArray s = node.value("scale").toArray();
    const QJsonArray p = node.value("translation").toArray();
    Mat3 rotation;
    if (q.size() == 4) {
        double x = q[0].toDouble(), y = q[1].toDouble(), z = q[2].toDouble(), w = q[3].toDouble();
        const double n = std::sqrt(x * x + y * y + z * z + w * w);
        if (n > 0.0) {
            x /= n;
            y /= n;
            z /= n;
            w /= n;
            rotation.m = {{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                           {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                           {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}};
        }
    }
    const Mat3 scale = s.size() == 3 ? Mat3::diagonal(s[0].toDouble(1), s[1].toDouble(1), s[2].toDouble(1)) : Mat3::identity();
    t.linear = rotation * scale;
    if (p.size() == 3) t.translation = {p[0].toDouble(), p[1].toDouble(), p[2].toDouble()};
    return t;
}

bool addMesh(Gltf& g, int meshIndex, const Affine& world, const QString& nodeName, Result* result, std::size_t* triangles) {
    const QJsonArray meshes = g.root.value("meshes").toArray();
    if (meshIndex < 0 || meshIndex >= meshes.size()) return g.fail(QStringLiteral("A node refers to a missing mesh."));
    const QJsonObject mesh = meshes[meshIndex].toObject();
    QString name = nodeName.isEmpty() ? mesh.value("name").toString() : nodeName;
    if (name.isEmpty()) name = QStringLiteral("Mesh %1").arg(meshIndex + 1);
    Solid solid{name, {}};
    const auto place = [&](const Vec3& v) {
        const Vec3 p = world.apply(v);
        return Vec3{p.x, -p.z, p.y} * 100.0;
    };
    const bool mirrored = world.linear.determinant() < 0.0;
    for (const QJsonValue& pv : mesh.value("primitives").toArray()) {
        const QJsonObject prim = pv.toObject();
        if (prim.value("extensions").toObject().contains("KHR_draco_mesh_compression"))
            return g.fail(QStringLiteral("The file uses Draco mesh compression. Re-export the model without compression."));
        const int mode = prim.value("mode").toInt(4);
        if (mode != 4 && mode != 5 && mode != 6) continue;
        std::vector<Vec3> points;
        if (!positions(g, prim.value("attributes").toObject().value("POSITION").toInt(-1), points)) return false;
        std::vector<quint32> list;
        if (prim.contains("indices")) {
            if (!indices(g, prim.value("indices").toInt(-1), list)) return false;
        } else {
            list.resize(points.size());
            for (std::size_t i = 0; i < list.size(); ++i) list[i] = static_cast<quint32>(i);
        }
        const quint32 base = static_cast<quint32>(solid.mesh.vertices.size());
        for (const Vec3& p : points) solid.mesh.vertices.push_back(place(p));
        const std::size_t count = mode == 4 ? list.size() / 3 : (list.size() >= 3 ? list.size() - 2 : 0);
        if ((*triangles += count) > kMaxTriangles) return g.fail(QStringLiteral("The geometry has more than %1 triangles.").arg(kMaxTriangles));
        for (std::size_t t = 0; t < count; ++t) {
            quint32 a, b, c;
            if (mode == 4) {
                a = list[3 * t];
                b = list[3 * t + 1];
                c = list[3 * t + 2];
            } else if (mode == 5) {
                a = list[t];
                b = list[t + 1 + t % 2];
                c = list[t + 2 - t % 2];
            } else {
                a = list[t + 1];
                b = list[t + 2];
                c = list[0];
            }
            if (a >= points.size() || b >= points.size() || c >= points.size()) return g.fail(QStringLiteral("A triangle refers to a missing vertex."));
            if (mirrored) std::swap(b, c);
            solid.mesh.indices.insert(solid.mesh.indices.end(), {base + a, base + b, base + c});
        }
    }
    if (!solid.mesh.empty()) result->solids.push_back(std::move(solid));
    return true;
}

bool walk(Gltf& g, int index, const Affine& parent, int depth, Result* result, std::size_t* triangles, int* visited) {
    const QJsonArray nodes = g.root.value("nodes").toArray();
    if (index < 0 || index >= nodes.size() || depth > 64 || ++*visited > 100000) return g.fail(QStringLiteral("The node tree of the file is invalid."));
    const QJsonObject node = nodes[index].toObject();
    const Affine world = parent * nodeAffine(node);
    if (node.contains("mesh") && !addMesh(g, node.value("mesh").toInt(-1), world, node.value("name").toString(), result, triangles)) return false;
    for (const QJsonValue& c : node.value("children").toArray())
        if (!walk(g, c.toInt(-1), world, depth + 1, result, triangles, visited)) return false;
    return true;
}

}

bool readGltf(const QString& path, Result* result, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxFileBytes) {
        *error = QStringLiteral("The file could not be opened or is larger than 1 GB.");
        return false;
    }
    const QByteArray data = file.readAll();
    QByteArray json = data;
    QByteArray binary;
    if (data.startsWith("glTF")) {
        if (data.size() < 20 || qFromLittleEndian<quint32>(data.constData() + 4) != 2) {
            *error = QStringLiteral("Only glTF version 2 is supported.");
            return false;
        }
        qint64 at = 12;
        json.clear();
        while (at + 8 <= data.size()) {
            const quint32 length = qFromLittleEndian<quint32>(data.constData() + at);
            const quint32 type = qFromLittleEndian<quint32>(data.constData() + at + 4);
            if (at + 8 + qint64(length) > data.size()) {
                *error = QStringLiteral("The GLB file is truncated.");
                return false;
            }
            if (type == 0x4E4F534A) json = data.mid(at + 8, length);
            else if (type == 0x004E4942 && binary.isNull()) binary = data.mid(at + 8, length);
            at += 8 + qint64(length);
        }
    }
    QJsonParseError parse;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        *error = QStringLiteral("The file is not a valid glTF file.");
        return false;
    }
    Gltf g;
    g.root = document.object();
    if (!g.root.value("asset").toObject().value("version").toString().startsWith('2')) {
        *error = QStringLiteral("Only glTF version 2 is supported.");
        return false;
    }
    for (const QJsonValue& e : g.root.value("extensionsRequired").toArray()) {
        const QString name = e.toString();
        if (name == "KHR_draco_mesh_compression" || name == "EXT_meshopt_compression" || name == "KHR_mesh_quantization") {
            *error = QStringLiteral("The file uses the extension %1. Re-export the model without mesh compression.").arg(name);
            return false;
        }
    }
    const QDir folder = QFileInfo(path).absoluteDir();
    for (const QJsonValue& bv : g.root.value("buffers").toArray()) {
        const QString uri = bv.toObject().value("uri").toString();
        if (uri.isEmpty()) {
            g.buffers.push_back(binary);
        } else if (uri.startsWith("data:")) {
            const int comma = uri.indexOf(',');
            g.buffers.push_back(comma < 0 ? QByteArray() : QByteArray::fromBase64(uri.mid(comma + 1).toLatin1()));
        } else {
            const QString relative = QDir::cleanPath(QUrl::fromPercentEncoding(uri.toUtf8()));
            if (QDir::isAbsolutePath(relative) || relative.contains(':') || relative == ".." || relative.startsWith("../")) {
                *error = QStringLiteral("The file refers to data outside its own folder.");
                return false;
            }
            QFile part(folder.filePath(relative));
            if (!part.open(QIODevice::ReadOnly) || part.size() > kMaxFileBytes) {
                *error = QStringLiteral("The data file %1, which belongs to this glTF file, could not be read. Keep both files in the same folder.").arg(relative);
                return false;
            }
            g.buffers.push_back(part.readAll());
        }
    }
    std::vector<int> roots;
    const QJsonArray scenes = g.root.value("scenes").toArray();
    const QJsonArray nodes = g.root.value("nodes").toArray();
    const int scene = g.root.value("scene").toInt(0);
    if (scene >= 0 && scene < scenes.size()) {
        for (const QJsonValue& v : scenes[scene].toObject().value("nodes").toArray()) roots.push_back(v.toInt(-1));
    } else {
        std::vector<char> child(static_cast<std::size_t>(nodes.size()), 0);
        for (const QJsonValue& n : nodes)
            for (const QJsonValue& c : n.toObject().value("children").toArray())
                if (c.toInt(-1) >= 0 && c.toInt() < nodes.size()) child[std::size_t(c.toInt())] = 1;
        for (int i = 0; i < nodes.size(); ++i)
            if (!child[std::size_t(i)]) roots.push_back(i);
    }
    std::size_t triangles = 0;
    int visited = 0;
    for (const int root : roots)
        if (!walk(g, root, Affine{}, 0, result, &triangles, &visited)) {
            *error = g.error;
            return false;
        }
    return true;
}

}
