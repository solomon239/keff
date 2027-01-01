#include <QApplication>
#include <QDataStream>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <sstream>

#include <zlib.h>

#include "app/Document.h"
#include "import/GeometryImport.h"
#include "model/Scene.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <IGESControl_Writer.hxx>
#include <Interface_Static.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <STEPControl_Writer.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopoDS_Compound.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

using namespace keff;
namespace gi = keff::geometry_import;

static int failures = 0;
#define CHECK(condition)                                                  \
    do {                                                                  \
        if (!(condition)) {                                               \
            std::printf("FAIL line %d: %s\n", __LINE__, #condition);      \
            ++failures;                                                   \
        }                                                                 \
    } while (0)
static bool near(double a, double b, double tolerance) { return std::abs(a - b) <= tolerance; }

static QTemporaryDir dir;
static QString file(const char* name) { return dir.filePath(QString::fromUtf8(name)); }
static void write(const QString& path, const QByteArray& data) {
    QFile f(path);
    if (f.open(QIODevice::WriteOnly)) f.write(data);
}

static TriMesh box(const Vec3& lo, const Vec3& hi) {
    TriMesh m;
    for (int i = 0; i < 8; ++i) m.vertices.push_back({(i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z});
    const int faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
    for (const auto& f : faces)
        for (const int i : {f[0], f[1], f[2], f[0], f[2], f[3]}) m.indices.push_back(std::uint32_t(i));
    return m;
}

static QByteArray asciiStl(const std::vector<std::pair<QByteArray, TriMesh>>& solids) {
    QByteArray out;
    for (const auto& [name, m] : solids) {
        out += "solid " + name + "\n";
        for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            out += "facet normal 0 0 0\nouter loop\n";
            for (int c = 0; c < 3; ++c) {
                const Vec3& v = m.vertices[m.indices[i + c]];
                out += "vertex " + QByteArray::number(v.x, 'g', 12) + " " + QByteArray::number(v.y, 'g', 12) + " " + QByteArray::number(v.z, 'g', 12) + "\n";
            }
            out += "endloop\nendfacet\n";
        }
        out += "endsolid " + name + "\n";
    }
    return out;
}

static QByteArray binaryStl(const TriMesh& m) {
    QByteArray out(80, ' ');
    out.replace(0, 5, "solid");
    QDataStream s(&out, QIODevice::Append);
    s.setByteOrder(QDataStream::LittleEndian);
    s.setFloatingPointPrecision(QDataStream::SinglePrecision);
    s << quint32(m.triangleCount());
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        s << 0.f << 0.f << 0.f;
        for (int c = 0; c < 3; ++c) {
            const Vec3& v = m.vertices[m.indices[i + c]];
            s << float(v.x) << float(v.y) << float(v.z);
        }
        s << quint16(0);
    }
    return out;
}

static gi::Result load(const QString& path, gi::Options options = {}) {
    gi::Result r;
    QString error;
    if (!gi::read(path, options, &r, &error)) {
        std::printf("FAIL import %s: %s\n", path.toUtf8().constData(), error.toUtf8().constData());
        ++failures;
    }
    return r;
}

static void expectBox(const gi::Result& r, const Vec3& lo, const Vec3& hi, double tolerance = 1e-5) {
    CHECK(r.solids.size() == 1);
    if (r.solids.size() != 1) return;
    const TriMesh& m = r.solids[0].mesh;
    const Vec3 size = hi - lo;
    CHECK(trimesh::isClosed(m));
    CHECK(near(m.signedVolume(), size.x * size.y * size.z, tolerance * size.x * size.y * size.z + 1e-9));
    const Aabb b = m.bounds();
    for (int k = 0; k < 3; ++k) {
        CHECK(near(b.lo[k], lo[k], tolerance));
        CHECK(near(b.hi[k], hi[k], tolerance));
    }
}

static void testStlAndObj() {
    gi::Options mm;
    const TriMesh cube = box({0, 0, 0}, {10, 20, 30});
    write(file("a.stl"), asciiStl({{"fuel", cube}}));
    expectBox(load(file("a.stl"), mm), {0, 0, 0}, {1, 2, 3});
    CHECK(load(file("a.stl"), mm).solids[0].name == "fuel");
    write(file("b.stl"), binaryStl(cube));
    expectBox(load(file("b.stl"), mm), {0, 0, 0}, {1, 2, 3});
    gi::Options yUp;
    yUp.yUp = true;
    yUp.centimetresPerUnit = 1.0;
    expectBox(load(file("b.stl"), yUp), {0, -30, 0}, {10, 0, 20});

    write(file("two.stl"), asciiStl({{"a", cube}, {"b", box({20, 0, 0}, {30, 10, 10})}}));
    CHECK(load(file("two.stl")).solids.size() == 2);
    TriMesh both = cube;
    both.append(box({20, 0, 0}, {30, 10, 10}));
    write(file("disjoint.stl"), binaryStl(both));
    CHECK(load(file("disjoint.stl")).solids.size() == 2);

    TriMesh hollow = box({0, 0, 0}, {10, 10, 10});
    hollow.append(box({2, 2, 2}, {8, 8, 8}));
    write(file("hollow.stl"), binaryStl(hollow));
    gi::Options cm;
    cm.centimetresPerUnit = 1.0;
    const auto h = load(file("hollow.stl"), cm);
    CHECK(h.solids.size() == 1);
    CHECK(near(h.solids[0].mesh.signedVolume(), 1000.0 - 216.0, 1e-6));
    const MeshSurface surface(h.solids[0].mesh, 1.0, Affine{});
    CHECK(surface.contains({1, 5, 5}));
    CHECK(!surface.contains({5, 5, 5}));
    CHECK(near(surface.distance({5, 5, 5}, {1, 0, 0}), 3.0, 1e-9));

    TriMesh open = cube;
    open.indices.resize(open.indices.size() - 6);
    write(file("open.stl"), binaryStl(open));
    const auto o = load(file("open.stl"));
    CHECK(o.solids.size() == 1 && !trimesh::isClosed(o.solids[0].mesh) && !o.warnings.isEmpty());

    const QByteArray obj =
        "# cube\nv 0 0 0\nv 10 0 0\nv 10 10 0\nv 0 10 0\nv 0 0 10\nv 10 0 10\nv 10 10 10\nv 0 10 10\n"
        "g sides\nf 1 4 3 2\nf 5/1/1 6/2/1 7/3/1 8/4/1\nf -8 -7 -3 -4\ng rest\nf 2 3 7 6\nf 3 4 8 7\nf 4 1 5 8\n";
    write(file("c.obj"), obj);
    expectBox(load(file("c.obj"), cm), {0, 0, 0}, {10, 10, 10});

    write(file("l.obj"),
          "v 0 0 0\nv 2 0 0\nv 2 1 0\nv 1 1 0\nv 1 2 0\nv 0 2 0\nv 0 0 1\nv 2 0 1\nv 2 1 1\nv 1 1 1\nv 1 2 1\nv 0 2 1\n"
          "f 6 5 4 3 2 1\nf 7 8 9 10 11 12\nf 1 2 8 7\nf 2 3 9 8\nf 3 4 10 9\nf 4 5 11 10\nf 5 6 12 11\nf 6 1 7 12\n");
    const auto l = load(file("l.obj"), cm);
    CHECK(l.solids.size() == 1 && near(l.solids[0].mesh.signedVolume(), 3.0, 1e-9));
}

static QByteArray gltfJson(const QByteArray& bufferEntry, int positionBytes, int indexBytes) {
    return "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
           "\"nodes\":[{\"name\":\"block\",\"translation\":[0,1,0],\"children\":[1]},{\"mesh\":0,\"scale\":[2,1,1]}],"
           "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],"
           "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":8,\"type\":\"VEC3\"},"
           "{\"bufferView\":1,\"componentType\":5123,\"count\":36,\"type\":\"SCALAR\"}],"
           "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":" + QByteArray::number(positionBytes) +
           "},{\"buffer\":0,\"byteOffset\":" + QByteArray::number(positionBytes) + ",\"byteLength\":" + QByteArray::number(indexBytes) +
           "}],\"buffers\":[" + bufferEntry + "]}";
}

static void testGltf() {
    const TriMesh cube = box({0, 0, 0}, {1, 1, 1});
    QByteArray bin;
    QDataStream s(&bin, QIODevice::WriteOnly);
    s.setByteOrder(QDataStream::LittleEndian);
    s.setFloatingPointPrecision(QDataStream::SinglePrecision);
    for (const Vec3& v : cube.vertices) s << float(v.x) << float(v.y) << float(v.z);
    for (const std::uint32_t i : cube.indices) s << quint16(i);
    const Vec3 lo{0, -100, 100}, hi{200, 0, 200};

    const QByteArray embedded = "{\"byteLength\":168,\"uri\":\"data:application/octet-stream;base64," + bin.toBase64() + "\"}";
    write(file("d.gltf"), gltfJson(embedded, 96, 72));
    expectBox(load(file("d.gltf")), lo, hi);
    CHECK(load(file("d.gltf")).solids[0].name == "Mesh 1");

    write(file("data.bin"), bin);
    write(file("e.gltf"), gltfJson("{\"byteLength\":168,\"uri\":\"data.bin\"}", 96, 72));
    expectBox(load(file("e.gltf")), lo, hi);

    QByteArray json = gltfJson("{\"byteLength\":168}", 96, 72);
    while (json.size() % 4) json += ' ';
    QByteArray glb;
    QDataStream g(&glb, QIODevice::WriteOnly);
    g.setByteOrder(QDataStream::LittleEndian);
    g << quint32(0x46546C67) << quint32(2) << quint32(12 + 8 + json.size() + 8 + bin.size());
    g << quint32(json.size()) << quint32(0x4E4F534A);
    g.writeRawData(json.constData(), json.size());
    g << quint32(bin.size()) << quint32(0x004E4942);
    g.writeRawData(bin.constData(), bin.size());
    write(file("f.glb"), glb);
    expectBox(load(file("f.glb")), lo, hi);

    gi::Result r;
    QString error;
    for (const char* uri : {"../data.bin", "%2e%2e/data.bin", "/etc/passwd", "file:///etc/passwd"}) {
        write(file("g.gltf"), gltfJson(QByteArray("{\"byteLength\":168,\"uri\":\"") + uri + "\"}", 96, 72));
        CHECK(!gi::read(file("g.gltf"), {}, &r, &error) && error.contains("outside its own folder"));
    }
    write(file("h.gltf"), gltfJson(embedded, 9999, 72));
    CHECK(!gi::read(file("h.gltf"), {}, &r, &error));
}

static QByteArray zip(const std::vector<std::pair<QByteArray, QByteArray>>& entries, bool deflated) {
    QByteArray out, central;
    for (const auto& [name, data] : entries) {
        QByteArray packed = data;
        if (deflated) {
            packed.resize(int(compressBound(uLong(data.size()))));
            z_stream z{};
            deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
            z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(data.constData()));
            z.avail_in = uInt(data.size());
            z.next_out = reinterpret_cast<Bytef*>(packed.data());
            z.avail_out = uInt(packed.size());
            deflate(&z, Z_FINISH);
            packed.resize(int(z.total_out));
            deflateEnd(&z);
        }
        const quint32 offset = quint32(out.size());
        const quint32 crc = quint32(crc32(0, reinterpret_cast<const Bytef*>(data.constData()), uInt(data.size())));
        const quint16 method = deflated ? 8 : 0;
        QDataStream l(&out, QIODevice::Append);
        l.setByteOrder(QDataStream::LittleEndian);
        l << quint32(0x04034b50) << quint16(20) << quint16(0) << method << quint32(0) << crc << quint32(packed.size()) << quint32(data.size())
          << quint16(name.size()) << quint16(0);
        l.writeRawData(name.constData(), name.size());
        l.writeRawData(packed.constData(), packed.size());
        QDataStream c(&central, QIODevice::Append);
        c.setByteOrder(QDataStream::LittleEndian);
        c << quint32(0x02014b50) << quint16(20) << quint16(20) << quint16(0) << method << quint32(0) << crc << quint32(packed.size())
          << quint32(data.size()) << quint16(name.size()) << quint16(0) << quint16(0) << quint16(0) << quint16(0) << quint32(0) << offset;
        c.writeRawData(name.constData(), name.size());
    }
    const quint32 start = quint32(out.size());
    out += central;
    QDataStream e(&out, QIODevice::Append);
    e.setByteOrder(QDataStream::LittleEndian);
    e << quint32(0x06054b50) << quint16(0) << quint16(0) << quint16(entries.size()) << quint16(entries.size()) << quint32(central.size()) << start << quint16(0);
    return out;
}

static QByteArray meshXml(const TriMesh& m) {
    QByteArray x = "<mesh><vertices>";
    for (const Vec3& v : m.vertices)
        x += "<vertex x=\"" + QByteArray::number(v.x) + "\" y=\"" + QByteArray::number(v.y) + "\" z=\"" + QByteArray::number(v.z) + "\"/>";
    x += "</vertices><triangles>";
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3)
        x += "<triangle v1=\"" + QByteArray::number(m.indices[i]) + "\" v2=\"" + QByteArray::number(m.indices[i + 1]) + "\" v3=\"" +
             QByteArray::number(m.indices[i + 2]) + "\"/>";
    return x + "</triangles></mesh>";
}

static void test3mf() {
    const QByteArray head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><model unit=\"inch\" xmlns=\"http://schemas.microsoft.com/3dmanufacturing/core/2015/02\">";
    const QByteArray model = head + "<resources><object id=\"1\" name=\"pin\" type=\"model\">" + meshXml(box({0, 0, 0}, {1, 1, 1})) +
                             "</object><object id=\"2\"><components><component objectid=\"1\" transform=\"-1 0 0 0 1 0 0 0 1 0 0 0\"/></components></object>"
                             "</resources><build><item objectid=\"2\" transform=\"1 0 0 0 1 0 0 0 1 10 0 0\"/></build></model>";
    for (const bool deflated : {false, true}) {
        write(file("i.3mf"), zip({{"3D/3dmodel.model", model}}, deflated));
        const auto r = load(file("i.3mf"));
        expectBox(r, {9 * 2.54, 0, 0}, {10 * 2.54, 2.54, 2.54});
        CHECK(r.solids.size() == 1 && r.solids[0].name == "pin");
    }
    const QByteArray outer = head + "<resources><object id=\"5\"><components><component p:path=\"/3D/Objects/a.model\" xmlns:p=\"urn:p\" objectid=\"1\"/></components></object></resources><build><item objectid=\"5\"/></build></model>";
    const QByteArray inner = head + "<resources><object id=\"1\">" + meshXml(box({0, 0, 0}, {1, 1, 1})) + "</object></resources><build/></model>";
    write(file("j.3mf"), zip({{"3D/3dmodel.model", outer}, {"3D/Objects/a.model", inner}}, true));
    expectBox(load(file("j.3mf")), {0, 0, 0}, {2.54, 2.54, 2.54});

    gi::Result r;
    QString error;
    const QByteArray good = zip({{"3D/3dmodel.model", model}}, true);
    for (int cut : {0, 3, 30, int(good.size() / 2), int(good.size() - 5)}) {
        write(file("k.3mf"), good.left(cut));
        CHECK(!gi::read(file("k.3mf"), {}, &r, &error));
    }
    std::mt19937 random(7);
    for (int i = 0; i < 300; ++i) {
        QByteArray damaged = good;
        for (int k = 0; k < 4; ++k) damaged[int(random() % damaged.size())] = char(random());
        write(file("k.3mf"), damaged);
        gi::read(file("k.3mf"), {}, &r, &error);
    }
    const QByteArray loop = head + "<resources><object id=\"1\"><components><component objectid=\"1\"/></components></object></resources><build><item objectid=\"1\"/></build></model>";
    write(file("k.3mf"), zip({{"3D/3dmodel.model", loop}}, false));
    CHECK(!gi::read(file("k.3mf"), {}, &r, &error));
}

static void testDamaged() {
    gi::Result r;
    QString error;
    std::mt19937 random(11);
    for (const char* suffix : {"stl", "obj", "glb", "gltf", "3mf", "step", "iges", "brep"}) {
        QByteArray noise(4096, 0);
        for (char& c : noise) c = char(random());
        const QString path = dir.filePath(QStringLiteral("noise.") + suffix);
        write(path, noise);
        CHECK(!gi::read(path, {}, &r, &error));
        write(path, QByteArray());
        CHECK(!gi::read(path, {}, &r, &error));
    }
    write(file("m.obj"), "v 0 0 0\nf 1 2 3\n");
    CHECK(!gi::read(file("m.obj"), {}, &r, &error));
    write(file("n.obj"), "v 0 0 nan\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    CHECK(!gi::read(file("n.obj"), {}, &r, &error));
}

static TopoDS_Shape cadBox(double x, double size) { return BRepPrimAPI_MakeBox(gp_Pnt(x, 0, 0), size, size, size).Shape(); }

static void testCad() {
    const double sphereVolume = 4.0 / 3.0 * kPi * 125.0;
    Handle(TDocStd_Document) document = new TDocStd_Document("BinXCAF");
    XCAFDoc_DocumentTool::Set(document->Main());
    const auto shapes = XCAFDoc_DocumentTool::ShapeTool(document->Main());
    const TDF_Label fuel = shapes->AddShape(cadBox(0, 25.4), false);
    TDataStd_Name::Set(fuel, TCollection_ExtendedString("Fuel"));
    const TDF_Label core = shapes->AddShape(BRepPrimAPI_MakeSphere(gp_Pnt(100, 0, 0), 50.0).Shape(), false);
    TDataStd_Name::Set(core, TCollection_ExtendedString("Core"));
    STEPCAFControl_Writer caf;
    CHECK(caf.Transfer(document));
    CHECK(caf.Write(file("cad.step").toUtf8().constData()) == IFSelect_RetDone);
    QByteArray millimetres;
    {
        QFile f(file("cad.step"));
        CHECK(f.open(QIODevice::ReadOnly));
        millimetres = f.readAll();
    }
    CHECK(millimetres.contains("SI_UNIT(.MILLI.,.METRE.)"));
    for (const auto& [declared, factor] : {std::pair<const char*, double>{".MILLI.", 1.0}, {".CENTI.", 10.0}, {"$", 1000.0}}) {
        QByteArray text = millimetres;
        text.replace("SI_UNIT(.MILLI.,.METRE.)", QByteArray("SI_UNIT(") + declared + ",.METRE.)");
        write(file("unit.stp"), text);
        const auto r = load(file("unit.stp"));
        CHECK(r.solids.size() == 2);
        if (r.solids.size() != 2) continue;
        CHECK(r.solids[0].name == "Fuel");
        CHECK(r.solids[1].name == "Core");
        CHECK(near(r.solids[0].mesh.signedVolume(), std::pow(2.54 * factor, 3), 1e-5 * std::pow(2.54 * factor, 3)));
        const double expected = sphereVolume * std::pow(factor, 3);
        CHECK(near(r.solids[1].mesh.signedVolume(), expected, 0.0015 * expected));
        CHECK(near(r.solids[1].mesh.bounds().center().x, 10.0 * factor, 2e-3 * factor));
        CHECK(trimesh::isClosed(r.solids[1].mesh));
    }

    {
        STEPControl_Writer writer;
        writer.Transfer(BRepPrimAPI_MakeSphere(50.0).Shape(), STEPControl_AsIs);
        writer.Write(file("s.stp").toUtf8().constData());
        double previous = 1.0;
        for (int quality = 0; quality < 3; ++quality) {
            gi::Options o;
            o.quality = quality;
            const auto r = load(file("s.stp"), o);
            if (r.solids.empty()) continue;
            const double deficit = 1.0 - r.solids[0].mesh.signedVolume() / sphereVolume;
            std::printf("sphere tessellation quality %d: %zu triangles, volume %.4f %% low\n", quality, r.solids[0].mesh.triangleCount(), 100 * deficit);
            CHECK(deficit > 0 && deficit < previous);
            previous = deficit;
        }
        CHECK(previous < 0.0003);
    }

    for (const int mode : {1, 0}) {
        IGESControl_Writer writer("MM", mode);
        writer.AddShape(cadBox(0, 10.0));
        writer.ComputeModel();
        const QString path = dir.filePath(QStringLiteral("cad_%1.igs").arg(mode));
        CHECK(writer.Write(path.toUtf8().constData()));
        expectBox(load(path), {0, 0, 0}, {1, 1, 1});
    }

    const TopoDS_Shape cut = BRepAlgoAPI_Cut(cadBox(0, 10.0), BRepPrimAPI_MakeSphere(gp_Pnt(5, 5, 5), 3.0).Shape()).Shape();
    TopoDS_Compound both;
    BRep_Builder builder;
    builder.MakeCompound(both);
    builder.Add(both, cut);
    builder.Add(both, cadBox(20, 2.0));
    std::ostringstream stream;
    BRepTools::Write(both, stream);
    write(file("t.brep"), QByteArray::fromStdString(stream.str()));
    gi::Options cm;
    cm.centimetresPerUnit = 1.0;
    const auto r = load(file("t.brep"), cm);
    CHECK(r.solids.size() == 2);
    if (r.solids.size() != 2) return;
    CHECK(near(r.solids[0].mesh.signedVolume(), 1000.0 - 4.0 / 3.0 * kPi * 27.0, 0.3));
    const MeshSurface s(r.solids[0].mesh, 1.0, Affine{});
    CHECK(!s.contains({5, 5, 5}));
    CHECK(s.contains({1, 1, 1}));
}

static void testTracking() {
    const TriMesh cube = box({-1, -2, -3}, {1, 2, 3});
    Affine world;
    world.linear = Mat3::fromEulerDegrees({20, -35, 50}) * Mat3::diagonal(-1, 1, 1);
    world.translation = {3, 4, 5};
    const MeshSurface mesh(cube, 2.0, world);
    const Affine inverse = world.inverse();
    const auto exact = [&](const Vec3& r) {
        const Vec3 p = inverse.apply(r);
        return std::abs(p.x) < 2 && std::abs(p.y) < 4 && std::abs(p.z) < 6;
    };
    std::mt19937_64 random(5);
    std::uniform_real_distribution<double> at(-10, 15), axis(-1, 1);
    int wrong = 0;
    for (int i = 0; i < 100000; ++i) {
        const Vec3 r{at(random), at(random), at(random)};
        const Vec3 u = Vec3{axis(random), axis(random), axis(random)}.normalized();
        if (mesh.contains(r) != exact(r)) ++wrong;
        const double d = mesh.distance(r, u);
        if (d < kInf) {
            const Vec3 q = r + u * d;
            if (mesh.containsDirectional(q, u) == exact(r)) ++wrong;
        } else if (exact(r)) {
            ++wrong;
        }
    }
    CHECK(wrong == 0);

    const MeshSurface plain(box({0, 0, 0}, {1, 1, 1}), 1.0, Affine{});
    int leaks = 0;
    for (int i = 0; i < 20000; ++i) {
        std::uniform_real_distribution<double> inside(0.05, 0.95);
        const Vec3 r{inside(random), inside(random), inside(random)};
        Vec3 target{double(random() & 1), double(random() & 1), double(random() & 1)};
        if (i % 2) target[int(random() % 3)] = inside(random);
        const Vec3 u = (target - r).normalized();
        const double d = plain.distance(r, u);
        if (!near(d, (target - r).norm(), 1e-9)) ++leaks;
        else if (plain.containsDirectional(r + u * d, u)) ++leaks;
    }
    CHECK(leaks == 0);

    write(file("ball.stp"), QByteArray());
    STEPControl_Writer writer;
    writer.Transfer(BRepPrimAPI_MakeSphere(50.0).Shape(), STEPControl_AsIs);
    writer.Write(file("ball.stp").toUtf8().constData());
    const auto ball = load(file("ball.stp"));
    if (ball.solids.empty()) return;
    const MeshSurface sphere(ball.solids[0].mesh, 1.0, Affine{});
    int bad = 0;
    for (int i = 0; i < 100000; ++i) {
        const Vec3 u = Vec3{axis(random), axis(random), axis(random)}.normalized();
        const double d = sphere.distance({}, u);
        if (!(d > 4.99 && d < 5.00001)) ++bad;
        else if (sphere.distance(u * d, u) < kInf || sphere.containsDirectional(u * d, u) || !sphere.containsDirectional(u * d, -u)) ++bad;
    }
    CHECK(bad == 0);
}

static void testDocument() {
    write(file("p.stl"), asciiStl({{"left", box({0, 0, 0}, {10, 10, 10})}, {"right", box({10, 0, 0}, {20, 10, 10})}}));
    Document doc{Project{}};
    QString error;
    QStringList warnings;
    gi::Options cm;
    cm.centimetresPerUnit = 1.0;
    CHECK(doc.importGeometry(file("p.stl"), cm, &warnings, &error));
    CHECK(doc.project().bodies.size() == 2 && doc.selection().size() == 2);
    if (doc.project().bodies.size() != 2) return;
    const Body first = doc.project().bodies[0];
    CHECK(first.name == "left" && first.primitive == PrimitiveKind::Mesh);
    const Aabb bounds = scene::worldBounds(doc.project().bodies[1], Affine{});
    CHECK(near(bounds.lo.x, 10, 1e-9) && near(bounds.hi.x, 20, 1e-9) && near(bounds.lo.z, 0, 1e-9));
    CHECK(doc.importGeometry(file("p.stl"), cm, &warnings, &error));
    CHECK(doc.project().bodies.size() == 4 && doc.project().bodies[2].name == "left(2)");

    doc.undoStack()->undo();
    CHECK(doc.project().bodies.size() == 2);
    doc.undoStack()->undo();
    CHECK(doc.project().bodies.empty());
    doc.undoStack()->redo();
    CHECK(doc.project().bodies.size() == 2 && doc.project().bodies[0].geometry);

    CHECK(doc.save(file("m.kfs"), &error));
    const QByteArray full = QJsonDocument(doc.project().toJson()).toJson();
    const QByteArray light = QJsonDocument(doc.project().toJson(false)).toJson();
    CHECK(full.contains("\"data\"") && !light.contains("\"data\""));
    Document* loaded = nullptr;
    CHECK(Document::load(file("m.kfs"), &loaded, &error));
    if (loaded) {
        CHECK(loaded->project().bodies.size() == 2 && loaded->project().bodies[0].geometry);
        delete loaded;
    }
    const auto asset = doc.project().bodies[0].geometry;
    const auto decoded = SolidAsset::decode(asset->encoded());
    CHECK(decoded && decoded->key() == asset->key());
    CHECK(!SolidAsset::decode("not a mesh"));

    Body solid = doc.project().bodies[0];
    solid.params[0] = 2.0;
    Region region;
    CHECK(scene::compileRegion(solid, Affine{}, &region));
    CHECK(region.contains({4, 5, 19}) && !region.contains({4, 5, 21}));
    Body hole;
    hole.kind = BodyKind::Primitive;
    hole.primitive = PrimitiveKind::Sphere;
    hole.params = {2, 0, 0, 0};
    hole.transform.position = {5, 5, 3};
    hole.material.hole = true;
    Body group;
    group.kind = BodyKind::Group;
    group.children = {doc.project().bodies[0], hole};
    CHECK(scene::compileRegion(group, Affine{}, &region));
    CHECK(region.contains({1, 1, 1}) && !region.contains({5, 5, 5}));
    int id = 0, counter = 0;
    Region::assignSurfaceIds(region, counter);
    CHECK(near(region.nextBoundary({5, 5, 5}, {1, 0, 0}, 0, &id), 2.0, 1e-9));
}

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    testStlAndObj();
    testGltf();
    test3mf();
    testDamaged();
    testCad();
    testTracking();
    testDocument();
    std::printf(failures ? "%d checks failed\n" : "import tests passed\n", failures);
    return failures ? 1 : 0;
}
