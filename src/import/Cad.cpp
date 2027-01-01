#include "import/GeometryImport.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <algorithm>
#include <cmath>
#include <sstream>

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepGProp.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <IGESCAFControl_Reader.hxx>
#include <Poly_Triangulation.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <Standard_Failure.hxx>
#include <TCollection_ExtendedString.hxx>
#include <TDF_Label.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Trsf.hxx>

namespace keff::geometry_import {

namespace {

struct Named {
    QString name;
    TopoDS_Shape shape;
};

QString nameOf(const TDF_Label& label) {
    Handle(TDataStd_Name) name;
    if (!label.FindAttribute(TDataStd_Name::GetID(), name)) return {};
    const QString text = QString::fromUtf16(reinterpret_cast<const char16_t*>(name->Get().ToExtString())).trimmed();
    if (text.startsWith("=>") || text.startsWith("Open CASCADE") || text == "SOLID" || text == "COMPOUND" || text == "SHELL") return {};
    return text;
}

void collect(const Handle(XCAFDoc_ShapeTool)& tool, const TDF_Label& label, const TopLoc_Location& location, const QString& inherited,
             int depth, std::vector<Named>& out) {
    if (depth > 64 || out.size() > 100000) return;
    TDF_Label target = label;
    TopLoc_Location here = location;
    QString name = inherited;
    if (XCAFDoc_ShapeTool::IsReference(label)) {
        here = location * XCAFDoc_ShapeTool::GetLocation(label);
        if (!XCAFDoc_ShapeTool::GetReferredShape(label, target)) return;
        if (!nameOf(label).isEmpty()) name = nameOf(label);
    }
    if (!nameOf(target).isEmpty()) name = nameOf(target);
    if (XCAFDoc_ShapeTool::IsAssembly(target)) {
        TDF_LabelSequence children;
        XCAFDoc_ShapeTool::GetComponents(target, children);
        for (int i = 1; i <= children.Length(); ++i) collect(tool, children.Value(i), here, name, depth + 1, out);
        return;
    }
    const TopoDS_Shape shape = XCAFDoc_ShapeTool::GetShape(target);
    if (!shape.IsNull()) out.push_back({name, shape.Moved(here)});
}

template <class Reader>
bool readDocument(const QString& path, const QString& fallback, std::vector<Named>& out) {
    Handle(TDocStd_Document) document = new TDocStd_Document("BinXCAF");
    XCAFDoc_DocumentTool::Set(document->Main());
    Reader reader;
    reader.SetNameMode(true);
    if (reader.ReadFile(path.toUtf8().constData()) != IFSelect_RetDone) return false;
    if (!reader.Transfer(document)) return false;
    const Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(document->Main());
    TDF_LabelSequence roots;
    tool->GetFreeShapes(roots);
    for (int i = 1; i <= roots.Length(); ++i) collect(tool, roots.Value(i), TopLoc_Location(), fallback, 0, out);
    return true;
}

double diagonal(const TopoDS_Shape& shape) {
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    if (box.IsVoid() || box.IsOpen()) return 0.0;
    double x0, y0, z0, x1, y1, z1;
    box.Get(x0, y0, z0, x1, y1, z1);
    return std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0));
}

int tessellate(const TopoDS_Shape& shape, double centimetres, int quality, TriMesh& mesh) {
    static constexpr double kLinear[3] = {1e-3, 3e-4, 1e-4};
    static constexpr double kAngular[3] = {0.15, 0.07, 0.035};
    const int q = std::clamp(quality, 0, 2);
    const double size = diagonal(shape);
    if (!(size > 0.0)) return 0;
    BRepTools::Clean(shape);
    BRepMesh_IncrementalMesh mesher(shape, size * kLinear[q], false, kAngular[q], true);
    int failed = 0;
    for (TopExp_Explorer it(shape, TopAbs_FACE); it.More(); it.Next()) {
        const TopoDS_Face face = TopoDS::Face(it.Current());
        TopLoc_Location location;
        const Handle(Poly_Triangulation) triangles = BRep_Tool::Triangulation(face, location);
        if (triangles.IsNull()) {
            ++failed;
            continue;
        }
        const gp_Trsf trsf = location.Transformation();
        const std::uint32_t base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int i = 1; i <= triangles->NbNodes(); ++i) {
            const gp_Pnt p = triangles->Node(i).Transformed(trsf);
            mesh.vertices.push_back(Vec3{p.X(), p.Y(), p.Z()} * centimetres);
        }
        const bool reversed = (face.Orientation() == TopAbs_REVERSED) != trsf.IsNegative();
        for (int i = 1; i <= triangles->NbTriangles(); ++i) {
            int a, b, c;
            triangles->Triangle(i).Get(a, b, c);
            if (reversed) std::swap(b, c);
            mesh.indices.insert(mesh.indices.end(), {base + a - 1, base + b - 1, base + c - 1});
        }
        if (mesh.triangleCount() > kMaxTriangles) break;
    }
    return failed;
}

}

bool readCad(const QString& path, const Options& options, Result* result, QString* error) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    const QString base = QFileInfo(path).completeBaseName();
    double centimetres = 0.1;
    try {
        std::vector<Named> shapes;
        if (suffix == "brep" || suffix == "brp") {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly) || file.size() > (qint64(1) << 30)) {
                *error = QStringLiteral("The file could not be opened or is larger than 1 GB.");
                return false;
            }
            std::istringstream stream(file.readAll().toStdString());
            TopoDS_Shape shape;
            BRep_Builder builder;
            BRepTools::Read(shape, stream, builder);
            if (shape.IsNull()) {
                *error = QStringLiteral("The file is not a readable OpenCASCADE BREP file.");
                return false;
            }
            shapes.push_back({base, shape});
            centimetres = options.centimetresPerUnit;
        } else {
            const bool step = suffix == "step" || suffix == "stp";
            const bool ok = step ? readDocument<STEPCAFControl_Reader>(path, base, shapes) : readDocument<IGESCAFControl_Reader>(path, base, shapes);
            if (!ok) {
                *error = step ? QStringLiteral("The file is not a readable STEP file.") : QStringLiteral("The file is not a readable IGES file.");
                return false;
            }
        }

        std::vector<Named> solids;
        TopoDS_Compound loose;
        BRep_Builder builder;
        builder.MakeCompound(loose);
        QString looseName;
        for (const Named& named : shapes) {
            for (TopExp_Explorer it(named.shape, TopAbs_SOLID); it.More(); it.Next()) solids.push_back({named.name, it.Current()});
            for (TopExp_Explorer it(named.shape, TopAbs_FACE, TopAbs_SOLID); it.More(); it.Next()) {
                builder.Add(loose, it.Current());
                if (looseName.isEmpty()) looseName = named.name;
            }
        }
        const bool haveLoose = TopExp_Explorer(loose, TopAbs_FACE).More();
        if (haveLoose) {
            if (solids.empty()) {
                BRepBuilderAPI_Sewing sewing(std::max(diagonal(loose) * 1e-6, 1e-4));
                sewing.Add(loose);
                sewing.Perform();
                solids.push_back({looseName, sewing.SewedShape()});
            } else {
                result->warnings << QStringLiteral("Surfaces that do not belong to any solid were omitted.");
            }
        }

        std::size_t triangles = 0;
        int failed = 0;
        double worst = 0.0;
        QHash<QString, int> used;
        for (const Named& named : solids) used[named.name]++;
        QHash<QString, int> next;
        for (const Named& named : solids) {
            const QString name = used.value(named.name) > 1 ? QStringLiteral("%1 [%2]").arg(named.name).arg(++next[named.name]) : named.name;
            Solid solid{name, {}};
            failed += tessellate(named.shape, centimetres, options.quality, solid.mesh);
            if ((triangles += solid.mesh.triangleCount()) > kMaxTriangles) {
                *error = QStringLiteral("The tessellated geometry has more than %1 triangles. Choose a coarser tessellation or simplify the model.").arg(kMaxTriangles);
                return false;
            }
            if (named.shape.ShapeType() == TopAbs_SOLID) {
                GProp_GProps properties;
                BRepGProp::VolumeProperties(named.shape, properties);
                const double exact = std::abs(properties.Mass()) * centimetres * centimetres * centimetres;
                TriMesh welded = trimesh::prepare(solid.mesh);
                if (exact > 0.0 && trimesh::isClosed(welded)) {
                    trimesh::orientOutward(welded);
                    worst = std::max(worst, std::abs(welded.signedVolume() - exact) / exact);
                }
            }
            result->solids.push_back(std::move(solid));
        }
        if (failed > 0) result->warnings << QStringLiteral("%1 face(s) could not be tessellated.").arg(failed);
        if (worst > 0.0)
            result->warnings << QStringLiteral("Tessellation changes the volume of a solid by at most %1 %. The mass of each body changes by the same fraction.").arg(worst * 100.0, 0, 'g', 2);
        return true;
    } catch (const Standard_Failure&) {
        *error = QStringLiteral("The CAD kernel could not process this file. It may be damaged.");
        return false;
    }
}

}
