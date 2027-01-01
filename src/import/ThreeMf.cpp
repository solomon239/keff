#include "import/GeometryImport.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QXmlStreamReader>
#include <QtEndian>
#include <zlib.h>

namespace keff::geometry_import {

namespace {

constexpr qint64 kMaxPartBytes = qint64(512) << 20;

class Package {
public:
    bool open(const QString& path) {
        file_.setFileName(path);
        if (!file_.open(QIODevice::ReadOnly)) return false;
        const qint64 size = file_.size();
        const qint64 tail = std::min<qint64>(size, 65557);
        file_.seek(size - tail);
        const QByteArray end = file_.read(tail);
        const int at = end.lastIndexOf(QByteArray("PK\x05\x06", 4));
        if (at < 0 || at + 22 > end.size()) return false;
        const quint16 count = qFromLittleEndian<quint16>(end.constData() + at + 10);
        const quint32 directorySize = qFromLittleEndian<quint32>(end.constData() + at + 12);
        const quint32 directoryStart = qFromLittleEndian<quint32>(end.constData() + at + 16);
        if (directoryStart == 0xFFFFFFFFu || qint64(directoryStart) + directorySize > size) return false;
        file_.seek(directoryStart);
        const QByteArray directory = file_.read(directorySize);
        qint64 p = 0;
        for (int i = 0; i < count; ++i) {
            if (p + 46 > directory.size() || qFromLittleEndian<quint32>(directory.constData() + p) != 0x02014b50) return false;
            const char* d = directory.constData() + p;
            Entry e;
            e.method = qFromLittleEndian<quint16>(d + 10);
            e.packed = qFromLittleEndian<quint32>(d + 20);
            e.size = qFromLittleEndian<quint32>(d + 24);
            e.offset = qFromLittleEndian<quint32>(d + 42);
            const int name = qFromLittleEndian<quint16>(d + 28);
            const int extra = qFromLittleEndian<quint16>(d + 30);
            const int comment = qFromLittleEndian<quint16>(d + 32);
            if (p + 46 + name > directory.size()) return false;
            entries_.insert(normalise(QString::fromUtf8(d + 46, name)), e);
            p += 46 + name + extra + comment;
        }
        return true;
    }

    static QString normalise(QString name) {
        while (name.startsWith('/')) name.remove(0, 1);
        return name.toLower();
    }

    bool read(const QString& name, QByteArray* out) {
        const auto it = entries_.constFind(normalise(name));
        if (it == entries_.constEnd() || it->size > kMaxPartBytes || it->packed > kMaxPartBytes) return false;
        file_.seek(it->offset);
        const QByteArray header = file_.read(30);
        if (header.size() != 30 || qFromLittleEndian<quint32>(header.constData()) != 0x04034b50) return false;
        file_.seek(it->offset + 30 + qFromLittleEndian<quint16>(header.constData() + 26) + qFromLittleEndian<quint16>(header.constData() + 28));
        const QByteArray packed = file_.read(it->packed);
        if (packed.size() != qint64(it->packed)) return false;
        if (it->method == 0) {
            *out = packed;
            return true;
        }
        if (it->method != 8) return false;
        out->resize(it->size);
        z_stream z{};
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return false;
        z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(packed.constData()));
        z.avail_in = static_cast<uInt>(packed.size());
        z.next_out = reinterpret_cast<Bytef*>(out->data());
        z.avail_out = static_cast<uInt>(out->size());
        const int status = inflate(&z, Z_FINISH);
        const bool ok = status == Z_STREAM_END && z.total_out == it->size;
        inflateEnd(&z);
        return ok;
    }

private:
    struct Entry {
        quint16 method = 0;
        quint32 packed = 0;
        quint32 size = 0;
        quint32 offset = 0;
    };
    QFile file_;
    QHash<QString, Entry> entries_;
};

struct Component {
    QString path;
    int id = 0;
    Affine transform;
};

struct Object {
    QString name;
    bool other = false;
    TriMesh mesh;
    std::vector<Component> components;
};

struct Model {
    double centimetres = 0.1;
    QHash<int, Object> objects;
    std::vector<Component> build;
};

Affine transformOf(const QString& text) {
    Affine t;
    const QStringList v = text.simplified().split(' ', Qt::SkipEmptyParts);
    if (v.size() != 12) return t;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) t.linear.m[r][c] = v[c * 3 + r].toDouble();
        t.translation[r] = v[9 + r].toDouble();
    }
    return t;
}

Component componentOf(const QXmlStreamAttributes& a, const QString& idName) {
    Component c;
    c.id = a.value(idName).toInt();
    c.transform = transformOf(a.value(QLatin1String("transform")).toString());
    for (const QXmlStreamAttribute& attribute : a)
        if (attribute.name() == QLatin1String("path")) c.path = attribute.value().toString();
    return c;
}

bool parseModel(const QByteArray& data, Model* model, std::size_t* triangles, QString* error) {
    QXmlStreamReader xml(data);
    Object object;
    int id = -1;
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::DTD) {
            *error = QStringLiteral("The 3MF file contains a document type declaration, which is not allowed.");
            return false;
        }
        if (token == QXmlStreamReader::StartElement) {
            const auto name = xml.name();
            const QXmlStreamAttributes a = xml.attributes();
            if (name == QLatin1String("model")) {
                const QString unit = a.value(QLatin1String("unit")).toString();
                if (unit == "micron") model->centimetres = 1e-4;
                else if (unit == "centimeter") model->centimetres = 1.0;
                else if (unit == "inch") model->centimetres = 2.54;
                else if (unit == "foot") model->centimetres = 30.48;
                else if (unit == "meter") model->centimetres = 100.0;
            } else if (name == QLatin1String("object")) {
                object = {};
                id = a.value(QLatin1String("id")).toInt();
                object.name = a.value(QLatin1String("name")).toString();
                const QString type = a.value(QLatin1String("type")).toString();
                object.other = type == "support" || type == "solidsupport";
            } else if (name == QLatin1String("vertex") && id >= 0) {
                object.mesh.vertices.push_back({a.value(QLatin1String("x")).toDouble(), a.value(QLatin1String("y")).toDouble(), a.value(QLatin1String("z")).toDouble()});
                if (object.mesh.vertices.size() > kMaxTriangles * 3) {
                    *error = QStringLiteral("The 3MF file has too many vertices.");
                    return false;
                }
            } else if (name == QLatin1String("triangle") && id >= 0) {
                for (const char* key : {"v1", "v2", "v3"}) {
                    bool ok = false;
                    const uint v = a.value(QLatin1String(key)).toUInt(&ok);
                    if (!ok || v >= object.mesh.vertices.size()) {
                        *error = QStringLiteral("The 3MF file has a triangle that refers to a missing vertex.");
                        return false;
                    }
                    object.mesh.indices.push_back(v);
                }
                if (++*triangles > kMaxTriangles) {
                    *error = QStringLiteral("The 3MF file has more than %1 triangles.").arg(kMaxTriangles);
                    return false;
                }
            } else if (name == QLatin1String("component") && id >= 0) {
                object.components.push_back(componentOf(a, QStringLiteral("objectid")));
            } else if (name == QLatin1String("item")) {
                model->build.push_back(componentOf(a, QStringLiteral("objectid")));
            }
        } else if (token == QXmlStreamReader::EndElement && xml.name() == QLatin1String("object")) {
            model->objects.insert(id, std::move(object));
            object = {};
            id = -1;
        }
    }
    if (xml.hasError()) {
        *error = QStringLiteral("The 3MF model could not be read: %1").arg(xml.errorString());
        return false;
    }
    return true;
}

struct Assembly {
    Package package;
    QHash<QString, Model> models;
    Result* result = nullptr;
    std::size_t parsed = 0;
    std::size_t placed = 0;
    int visited = 0;
    QString error;

    Model* model(const QString& path) {
        const QString key = Package::normalise(path);
        auto it = models.find(key);
        if (it != models.end()) return &it.value();
        QByteArray data;
        if (!package.read(path, &data)) {
            error = QStringLiteral("The 3MF package is missing the part %1 or it is damaged.").arg(path);
            return nullptr;
        }
        Model m;
        if (models.size() > 1000 || !parseModel(data, &m, &parsed, &error)) return nullptr;
        return &models.insert(key, std::move(m)).value();
    }

    bool place(const QString& path, const Component& c, const Affine& parent, double centimetres, const QString& outerName, int depth) {
        if (depth > 32 || ++visited > 100000) {
            error = QStringLiteral("The components of the 3MF file are nested too deeply.");
            return false;
        }
        const QString source = c.path.isEmpty() ? path : c.path;
        Model* m = model(source);
        if (!m) return false;
        if (!m->objects.contains(c.id)) {
            error = QStringLiteral("The 3MF file refers to a missing object.");
            return false;
        }
        const Object object = m->objects.value(c.id);
        if (object.other) return true;
        const Affine world = parent * c.transform;
        const QString name = !object.name.isEmpty() ? object.name : outerName;
        if (!object.mesh.empty()) {
            if ((placed += object.mesh.triangleCount()) > kMaxTriangles) {
                error = QStringLiteral("The geometry has more than %1 triangles.").arg(kMaxTriangles);
                return false;
            }
            Solid solid{name, object.mesh};
            for (Vec3& v : solid.mesh.vertices) v = world.apply(v) * centimetres;
            if (world.linear.determinant() < 0.0)
                for (std::size_t i = 0; i + 2 < solid.mesh.indices.size(); i += 3) std::swap(solid.mesh.indices[i + 1], solid.mesh.indices[i + 2]);
            result->solids.push_back(std::move(solid));
        }
        for (const Component& child : object.components)
            if (!place(source, child, world, centimetres, name, depth + 1)) return false;
        return true;
    }
};

}

bool read3mf(const QString& path, Result* result, QString* error) {
    Assembly assembly;
    assembly.result = result;
    if (!assembly.package.open(path)) {
        *error = QStringLiteral("The file is not a readable 3MF package.");
        return false;
    }
    QString root = QStringLiteral("3D/3dmodel.model");
    QByteArray relations;
    if (assembly.package.read(QStringLiteral("_rels/.rels"), &relations)) {
        QXmlStreamReader xml(relations);
        while (!xml.atEnd()) {
            xml.readNext();
            if (xml.isStartElement() && xml.name() == QLatin1String("Relationship") &&
                xml.attributes().value(QLatin1String("Type")).endsWith(QLatin1String("/3dmodel")))
                root = xml.attributes().value(QLatin1String("Target")).toString();
        }
    }
    Model* main = assembly.model(root);
    if (!main) {
        *error = assembly.error;
        return false;
    }
    const std::vector<Component> build = main->build;
    const double centimetres = main->centimetres;
    const QString base = QFileInfo(path).completeBaseName();
    for (const Component& item : build)
        if (!assembly.place(root, item, Affine{}, centimetres, base, 0)) {
            *error = assembly.error;
            return false;
        }
    return true;
}

}
