#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDragEnterEvent>
#include <QJsonDocument>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QSettings>
#include <QSurfaceFormat>
#include <QTimer>
#include <QWheelEvent>
#include <cstdio>

#include "app/Document.h"
#include "app/Theme.h"
#include "gl/Viewport3D.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-62s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

bool near(double a, double b, double tol = 1e-6) { return std::abs(a - b) <= tol * std::max(1.0, std::abs(b)); }

void wait(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

void mouse(QWidget* w, QEvent::Type type, const QPointF& pos, Qt::MouseButton button, Qt::MouseButtons buttons, Qt::KeyboardModifiers mods = {}) {
    QMouseEvent e(type, pos, w->mapToGlobal(pos), button, buttons, mods);
    QApplication::sendEvent(w, &e);
}

void drag(QWidget* w, const QPointF& from, const QPointF& to, Qt::MouseButton button = Qt::LeftButton, Qt::KeyboardModifiers mods = {}) {
    mouse(w, QEvent::MouseButtonPress, from, button, button, mods);
    const int steps = 8;
    for (int i = 1; i <= steps; ++i) {
        mouse(w, QEvent::MouseMove, from + (to - from) * (double(i) / steps), Qt::NoButton, button, mods);
        wait(10);
    }
    mouse(w, QEvent::MouseButtonRelease, to, button, Qt::NoButton, mods);
    wait(60);
}

Vec3 basePos(Document& d, int id) { return scene::basePosition(scene::worldBounds(*d.project().find(id), Affine{})); }

}

int main(int argc, char** argv) {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    QSurfaceFormat::setDefaultFormat(format);
    QApplication app(argc, argv);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    theme::apply(app);

    Project p;
    p.mode = SimMode::Transient;
    p.background = Material::air();
    Document doc(p);
    Viewport3D view(&doc);
    view.resize(1000, 700);
    view.show();
    wait(300);

    const int a = doc.addPrimitive(PrimitiveKind::Cuboid, {0, 0, 0});
    doc.editBody(a, "size", [](Body& b, Project&) { b.params = {10, 10, 10, 0}; });
    const int b = doc.addPrimitive(PrimitiveKind::Cylinder, {25, 8, 0});
    view.fitAll();
    wait(300);
    view.grabFramebuffer();
    wait(100);

    doc.clearSelection();
    const QPointF centerA = view.screenPoint({0, 0, 5});
    mouse(&view, QEvent::MouseButtonPress, centerA, Qt::LeftButton, Qt::LeftButton);
    mouse(&view, QEvent::MouseButtonRelease, centerA, Qt::LeftButton, Qt::NoButton);
    check(doc.selection() == std::set<int>{a}, "click on a body selects it");

    const Vec3 before = basePos(doc, a);
    view.setSnapSize(1.0);
    drag(&view, centerA, centerA + QPointF(90, 0));
    const Vec3 after = basePos(doc, a);
    check(std::abs(after.x - before.x) > 3.0 || std::abs(after.y - before.y) > 3.0, "dragging a body moves it");
    check(near(after.z, before.z), "plane drag keeps the height");
    check(near(after.x, std::round(after.x)) && near(after.y, std::round(after.y)), "dragged position snaps to the grid");
    doc.undoStack()->undo();
    check(near(basePos(doc, a).x, before.x) && near(basePos(doc, a).y, before.y), "a whole drag is one undo step");
    doc.undoStack()->redo();

    view.grabFramebuffer();
    wait(100);
    const Aabb box = scene::worldBounds(*doc.project().find(a), Affine{});
    const Vec3 c = box.center();
    const double scale = view.screenPoint(c + Vec3{3, 0, 0}).x() - view.screenPoint(c).x();
    (void)scale;
    const QPointF arrowTip = view.screenPoint(c + Vec3{view.snapSize() * 0 + 0.0, 0, 0});
    (void)arrowTip;

    {
        doc.selectOnly(a);
        const QPointF empty(40, 60);
        const double yaw0 = view.cameraYaw();
        drag(&view, empty, empty + QPointF(120, 30));
        check(std::abs(view.cameraYaw() - yaw0) > 10.0, "left-drag on empty space orbits the view");
        check(doc.selection().size() == 1, "orbiting does not clear the selection");
        mouse(&view, QEvent::MouseButtonPress, empty, Qt::LeftButton, Qt::LeftButton);
        mouse(&view, QEvent::MouseButtonRelease, empty, Qt::LeftButton, Qt::NoButton);
        check(doc.selection().empty(), "clicking empty space clears the selection");

        const double d0 = view.cameraDistance();
        QWheelEvent zoomIn(QPointF(500, 350), view.mapToGlobal(QPointF(500, 350)), QPoint(), QPoint(0, 120), Qt::NoButton, {}, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&view, &zoomIn);
        check(view.cameraDistance() < d0, "scrolling up zooms in");
        QWheelEvent zoomOut(QPointF(500, 350), view.mapToGlobal(QPointF(500, 350)), QPoint(), QPoint(0, -240), Qt::NoButton, {}, Qt::NoScrollPhase, false);
        QApplication::sendEvent(&view, &zoomOut);
        check(view.cameraDistance() > d0 * 0.95, "scrolling down zooms out");
        QWheelEvent gentle(QPointF(500, 350), view.mapToGlobal(QPointF(500, 350)), QPoint(), QPoint(0, 18), Qt::NoButton, {}, Qt::NoScrollPhase, false);
        const double d1 = view.cameraDistance();
        QApplication::sendEvent(&view, &gentle);
        check(view.cameraDistance() < d1 && view.cameraDistance() > d1 * 0.97, "small trackpad scroll steps zoom smoothly");

        const Vec3 t0 = view.cameraTarget();
        drag(&view, QPointF(60, 80), QPointF(160, 120), Qt::LeftButton, Qt::ShiftModifier);
        const Vec3 t1 = view.cameraTarget();
        check((t1 - t0).norm() > 0.5, "Shift + left-drag pans the view");

        view.grabFramebuffer();
        wait(100);
        const QPointF pa = view.screenPoint({0, 0, 5});
        const QPointF pb = view.screenPoint({30, 0, 5});
        doc.clearSelection();
        const QPointF from(std::min(pa.x(), pb.x()) - 60, std::min(pa.y(), pb.y()) - 90);
        const QPointF to(std::max(pa.x(), pb.x()) + 60, std::max(pa.y(), pb.y()) + 90);
        drag(&view, from, to, Qt::LeftButton, Qt::ControlModifier);
        check(doc.selection().size() >= 1, "Ctrl + left-drag box-selects bodies");
    }

    doc.selectOnly(b);
    doc.setBodyBasePosition(b, {30, 0, 5}, 7);
    check(near(basePos(doc, b).z, 5.0) && near(basePos(doc, b).x, 30.0), "typing a position (incl. height off ground) moves the body");

    doc.setSelection({a, b});
    const double ax = scene::worldBounds(*doc.project().find(a), Affine{}).center().x;
    doc.align(0, AlignEdge::Center);
    const double cx1 = scene::worldBounds(*doc.project().find(a), Affine{}).center().x;
    const double cx2 = scene::worldBounds(*doc.project().find(b), Affine{}).center().x;
    check(near(cx1, cx2, 1e-9), "align X-centre lines up two shapes");
    (void)ax;
    doc.align(2, AlignEdge::Min);
    check(near(scene::worldBounds(*doc.project().find(a), Affine{}).lo.z, scene::worldBounds(*doc.project().find(b), Affine{}).lo.z), "align bottoms levels two shapes");

    const Aabb pre = scene::selectionBounds(doc.project(), {a, b});
    doc.mirror(0);
    doc.mirror(0);
    const Aabb post = scene::selectionBounds(doc.project(), {a, b});
    check(near(pre.lo.x, post.lo.x, 1e-9) && near(pre.hi.x, post.hi.x, 1e-9), "mirroring twice returns to the start");
    doc.mirror(1);
    const Aabb mid = scene::selectionBounds(doc.project(), {a, b});
    check(near(mid.center().y, pre.center().y, 1e-9) && near(mid.size().y, pre.size().y, 1e-9), "mirror keeps the selection in place");

    const std::size_t count = doc.project().bodies.size();
    doc.copySelection();
    check(doc.canPaste(), "copy puts shapes on the clipboard");
    doc.paste();
    check(doc.project().bodies.size() == count + 2 && doc.selection().size() == 2, "paste adds the copies and selects them");
    doc.undoStack()->undo();
    check(doc.project().bodies.size() == count, "paste is undoable");

    doc.setSelection({a, b});
    const Aabb beforeGroup = scene::selectionBounds(doc.project(), {a, b});
    doc.groupSelection();
    check(doc.project().bodies.size() == count - 1 && doc.selection().size() == 1, "group merges selected shapes into one body");
    const int gid = *doc.selection().begin();
    check(doc.project().find(gid)->kind == BodyKind::Group && doc.project().find(gid)->name.startsWith("Group"), "group gets an automatic name");
    doc.editBody(gid, "move", [](Body& g, Project&) { g.transform.position += Vec3{5, 0, 0}; g.transform.euler.z = 90; });
    doc.ungroupSelection();
    check(doc.project().bodies.size() == count && doc.selection().size() == 2, "ungroup restores the shapes");
    const Aabb afterUngroup = scene::selectionBounds(doc.project(), doc.selection());
    check(near(afterUngroup.size().x, beforeGroup.size().y, 1e-6) && near(afterUngroup.size().y, beforeGroup.size().x, 1e-6),
          "ungroup keeps a rotated group's placement");
    doc.undoStack()->undo();
    doc.undoStack()->undo();
    doc.undoStack()->undo();

    auto* mime = new QMimeData;
    mime->setData("application/x-keff-shape", "primitive:pyramid");
    const std::size_t beforeDrop = doc.project().bodies.size();
    const QPointF dropAt = view.screenPoint({0, 0, 0}) + QPointF(40, 40);
    QDragEnterEvent enter(dropAt.toPoint(), Qt::CopyAction, mime, Qt::LeftButton, {});
    QApplication::sendEvent(&view, &enter);
    QDropEvent drop(dropAt, Qt::CopyAction, mime, Qt::LeftButton, {});
    QApplication::sendEvent(&view, &drop);
    check(doc.project().bodies.size() == beforeDrop + 1 && doc.project().bodies.back().primitive == PrimitiveKind::Pyramid, "dropping a shape from the library adds it");
    check(near(doc.project().bodies.back().transform.position.z, 0.0), "dropped shapes sit on the ground plane");
    delete mime;

    const int m = doc.addPrimitive(PrimitiveKind::Sphere, {0, 0, 20});
    doc.editBody(m, "mat", [](Body& body, Project& pr) {
        body.material.components = {{"Fe", 100.0}};
        body.material.density = 7.8;
        pr.assignName(body);
        Motion mo;
        mo.delta = {0, 0, 5};
        body.motions.append(mo);
        body.source.enabled = true;
        body.source.timed = true;
    });
    check(doc.project().find(m)->name == "Fe(1)", "auto name follows the material: Fe(1)");
    doc.setMode(SimMode::SteadyState);
    check(doc.project().find(m)->motions.isEmpty() && !doc.project().find(m)->source.timed, "Steady State strips motion and time functions");
    doc.undoStack()->undo();
    check(doc.project().find(m)->motions.size() == 1, "changing the type can be undone");

    const QString path = QDir::tempPath() + "/keff_roundtrip.kfs";
    QString error;
    check(doc.save(path, &error), "project saves as .kfs");
    Document* loaded = nullptr;
    check(Document::load(path, &loaded, &error), "project loads from .kfs");
    check(loaded && QJsonDocument(loaded->project().toJson()) == QJsonDocument(doc.project().toJson()), "save/load round trip is exact");
    check(!doc.isModified(), "saving clears the modified flag");
    doc.setSelection({a});
    const QString part = QDir::tempPath() + "/keff_part.kfp";
    check(doc.saveParts(part, doc.selection(), false, &error), "selection saves as .kfp");
    const std::size_t n0 = doc.project().bodies.size();
    check(doc.importParts(part, &error) && doc.project().bodies.size() == n0 + 1, "a .kfp part imports back as a new body");
    check(loaded->project().find(m) != nullptr, "loaded document keeps body ids");

    view.setStandardView("top");
    wait(100);
    const QImage img = view.grabFramebuffer();
    check(!img.isNull() && img.width() > 100, "viewport renders after view change");
    std::printf(failures ? "FAILED (%d)\n" : "BEHAVIOR OK\n", failures);
    return failures;
}
