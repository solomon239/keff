#include <QApplication>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "gl/Viewport3D.h"

namespace keff {

namespace {

constexpr const char* kShapeMime = "application/x-keff-shape";
constexpr double kFov = 40.0;

bool rayBoxHit(const Ray& ray, const Aabb& box, double* tNear) {
    double t0 = 0.0, t1 = kInf;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(ray.direction[i]) < 1e-12) {
            if (ray.origin[i] < box.lo[i] || ray.origin[i] > box.hi[i]) return false;
            continue;
        }
        double a = (box.lo[i] - ray.origin[i]) / ray.direction[i];
        double b = (box.hi[i] - ray.origin[i]) / ray.direction[i];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1) return false;
    }
    *tNear = t0;
    return true;
}

double rayTriangles(const Ray& ray, const Mesh& mesh, const Affine& world) {
    const Affine inv = world.inverse();
    const Vec3 o = inv.apply(ray.origin);
    const Vec3 d = inv.applyDirection(ray.direction);
    double best = kInf;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vec3 a = mesh.position(mesh.indices[i]);
        const Vec3 e1 = mesh.position(mesh.indices[i + 1]) - a;
        const Vec3 e2 = mesh.position(mesh.indices[i + 2]) - a;
        const Vec3 pv = d.cross(e2);
        const double det = e1.dot(pv);
        if (std::abs(det) < 1e-14) continue;
        const Vec3 tv = o - a;
        const double u = tv.dot(pv) / det;
        if (u < 0.0 || u > 1.0) continue;
        const Vec3 qv = tv.cross(e1);
        const double v = d.dot(qv) / det;
        if (v < 0.0 || u + v > 1.0) continue;
        const double t = e2.dot(qv) / det;
        if (t > 1e-9 && t < best) best = t;
    }
    return best;
}

double snapValue(double v, double step) { return std::round(v / step) * step; }

}

int Viewport3D::pickTop(const Ray& ray, double* distance) const {
    int best = 0;
    double bestT = kInf;
    for (const RenderItem& item : items_) {
        if (item.groupedHole) continue;
        double tBox = 0.0;
        if (!rayBoxHit(ray, item.bounds, &tBox) || tBox > bestT) continue;
        const double t = rayTriangles(ray, *item.mesh, item.world);
        if (t < bestT) {
            bestT = t;
            best = item.topId;
        }
    }
    if (distance) *distance = bestT;
    return best;
}

bool Viewport3D::intersectGround(const Ray& ray, double z, Vec3* out) const {
    if (std::abs(ray.direction.z) < 1e-9) return false;
    const double t = (z - ray.origin.z) / ray.direction.z;
    if (t <= 0.0) return false;
    *out = ray.origin + ray.direction * t;
    return true;
}

void Viewport3D::clampCamera() {
    pitch_ = std::clamp(pitch_, -89.5, 89.5);
    distance_ = std::clamp(distance_, 0.05, 1.0e6);
}

void Viewport3D::fitAll() {
    Aabb box;
    for (const RenderItem& item : items_) box.merge(item.bounds);
    if (!box.valid()) {
        target_ = {0, 0, 5};
        distance_ = 60.0;
    } else {
        target_ = box.center();
        const double radius = std::max(box.size().norm() * 0.5, 1.0);
        distance_ = radius / std::sin(radians(kFov) * 0.5) * 1.15;
    }
    clampCamera();
    update();
}

void Viewport3D::fitSelection() {
    const Aabb box = currentSelectionBounds();
    if (!box.valid()) {
        fitAll();
        return;
    }
    target_ = box.center();
    const double radius = std::max(box.size().norm() * 0.5, 0.5);
    distance_ = radius / std::sin(radians(kFov) * 0.5) * 1.3;
    clampCamera();
    update();
}

void Viewport3D::setStandardView(const QString& name) {
    if (name == "front") { yaw_ = -90; pitch_ = 0; }
    else if (name == "back") { yaw_ = 90; pitch_ = 0; }
    else if (name == "right") { yaw_ = 0; pitch_ = 0; }
    else if (name == "left") { yaw_ = 180; pitch_ = 0; }
    else if (name == "top") { yaw_ = -90; pitch_ = 89.5; }
    else if (name == "bottom") { yaw_ = -90; pitch_ = -89.5; }
    else { yaw_ = -50; pitch_ = 30; }
    if (items_.empty()) buildItems();
    fitAll();
}

void Viewport3D::applyDragDelta(const Vec3& raw) {
    Vec3 target = dragStartBase_ + raw;
    const bool free = QApplication::keyboardModifiers() & Qt::AltModifier;
    for (int i = 0; i < 3; ++i) {
        if (raw[i] == 0.0 && drag_ == Drag::MovePlane && i == 2) continue;
        if (!free) target[i] = snapValue(target[i], snap_);
    }
    Vec3 offset = target - dragStartBase_;
    if (drag_ == Drag::MovePlane) offset.z = 0.0;
    if (drag_ == Drag::MoveAxis)
        for (int i = 0; i < 3; ++i)
            if (i != activeAxis_) offset[i] = 0.0;
    const Vec3 delta = offset - dragApplied_;
    if (delta.norm2() == 0.0) return;
    doc_->translateSelection(delta, dragMergeId_);
    dragApplied_ = offset;
}

void Viewport3D::mousePressEvent(QMouseEvent* e) {
    setFocus();
    const QPointF pos = e->position();
    lastPos_ = pressPos_ = e->pos();
    dragMoved_ = false;
    if (e->button() == Qt::MiddleButton) {
        drag_ = Drag::Pan;
        return;
    }
    if (e->button() == Qt::RightButton) {
        drag_ = Drag::ContextPending;
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    if (e->modifiers() & Qt::AltModifier) {
        drag_ = Drag::Orbit;
        return;
    }
    int axis = 0;
    AlignEdge edge = AlignEdge::Min;
    if (alignMode_) {
        if (hitAlignDot(pos, &axis, &edge) >= 0) {
            doc_->align(axis, edge);
            return;
        }
    }
    const int gizmo = hitGizmo(pos);
    if (gizmo >= 0) {
        activeAxis_ = gizmo;
        drag_ = Drag::MoveAxis;
        dragStartBase_ = scene::basePosition(currentSelectionBounds());
        dragApplied_ = {};
        dragMergeId_ = 2000000 + dragSession_++;
        const Aabb box = currentSelectionBounds();
        const Vec3 dirs[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        const Ray ray = rayAt(pos);
        const Vec3 d = dirs[gizmo];
        const Vec3 w0 = box.center() - ray.origin;
        const double b = d.dot(ray.direction), dd = d.dot(w0), ee = ray.direction.dot(w0);
        const double denom = 1.0 - b * b;
        dragAxisStart_ = std::abs(denom) < 1e-9 ? 0.0 : (b * ee - dd) / denom;
        update();
        return;
    }
    double dist = 0.0;
    const Ray ray = rayAt(pos);
    const int top = pickTop(ray, &dist);
    const bool toggle = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
    if (top) {
        std::set<int> sel = doc_->selection();
        if (toggle) {
            if (sel.count(top)) sel.erase(top);
            else sel.insert(top);
            doc_->setSelection(sel);
        } else if (!sel.count(top)) {
            doc_->selectOnly(top);
        }
        pressedTop_ = top;
        if (doc_->selection().count(top)) {
            drag_ = Drag::MovePlane;
            dragAnchor_ = ray.origin + ray.direction * dist;
            dragStartBase_ = scene::basePosition(currentSelectionBounds());
            dragApplied_ = {};
            dragMergeId_ = 2000000 + dragSession_++;
        }
        return;
    }
    if (e->modifiers() & Qt::ControlModifier) {
        pressSelection_ = doc_->selection();
        drag_ = Drag::Rubber;
        rubber_ = QRect(e->pos(), e->pos());
        return;
    }
    if (e->modifiers() & Qt::ShiftModifier) {
        drag_ = Drag::Pan;
        return;
    }
    drag_ = Drag::Orbit;
    pressedEmpty_ = true;
    setCursor(Qt::ClosedHandCursor);
}

void Viewport3D::mouseMoveEvent(QMouseEvent* e) {
    const QPointF pos = e->position();
    const QPoint delta = e->pos() - lastPos_;
    lastPos_ = e->pos();
    const bool far = (e->pos() - pressPos_).manhattanLength() > 4;

    if (drag_ == Drag::ContextPending && far) drag_ = (e->modifiers() & Qt::ShiftModifier) ? Drag::Pan : Drag::Orbit;

    switch (drag_) {
    case Drag::Orbit:
        if (far) dragMoved_ = true;
        yaw_ -= delta.x() * 0.4;
        pitch_ += delta.y() * 0.4;
        clampCamera();
        update();
        return;
    case Drag::Pan: {
        const double scale = 2.0 * std::tan(radians(kFov) * 0.5) * distance_ / std::max(height(), 1);
        const QMatrix4x4 view = viewMatrix();
        const QVector3D right = view.row(0).toVector3D();
        const QVector3D up = view.row(1).toVector3D();
        target_ -= Vec3{right.x(), right.y(), right.z()} * (delta.x() * scale);
        target_ += Vec3{up.x(), up.y(), up.z()} * (delta.y() * scale);
        update();
        return;
    }
    case Drag::MoveAxis: {
        const Ray ray = rayAt(pos);
        const Aabb box = currentSelectionBounds();
        const Vec3 dirs[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        const Vec3 d = dirs[activeAxis_];
        const Vec3 w0 = (box.center()) - ray.origin;
        const double b = d.dot(ray.direction), dd = d.dot(w0), ee = ray.direction.dot(w0);
        const double denom = 1.0 - b * b;
        const double t = std::abs(denom) < 1e-9 ? 0.0 : (b * ee - dd) / denom;
        Vec3 raw;
        raw[activeAxis_] = (t - dragAxisStart_) + dragApplied_[activeAxis_];
        applyDragDelta(raw);
        return;
    }
    case Drag::MovePlane: {
        if (!dragMoved_ && !far) return;
        dragMoved_ = true;
        Vec3 point;
        if (!intersectGround(rayAt(pos), dragAnchor_.z, &point)) return;
        Vec3 raw = point - dragAnchor_;
        raw.z = 0.0;
        setCursor(Qt::SizeAllCursor);
        applyDragDelta(raw);
        return;
    }
    case Drag::Rubber: {
        rubber_.setBottomRight(e->pos());
        std::set<int> sel = pressSelection_;
        const QRect r = rubber_.normalized();
        if (r.width() > 3 || r.height() > 3) {
            std::unordered_map<int, Aabb> boxes;
            for (const RenderItem& item : items_)
                if (!item.groupedHole) boxes[item.topId].merge(item.bounds);
            for (const auto& [id, box] : boxes) {
                bool vis = false;
                const QPointF s = project(box.center(), &vis);
                if (vis && r.contains(s.toPoint())) sel.insert(id);
            }
            doc_->setSelection(sel);
        }
        update();
        return;
    }
    default:
        break;
    }

    if (e->buttons() == Qt::NoButton) {
        const int g = hitGizmo(pos);
        int top = 0;
        if (g < 0) top = pickTop(rayAt(pos), nullptr);
        if (g != hoverGizmo_ || top != hoverTop_) {
            hoverGizmo_ = g;
            hoverTop_ = top;
            setCursor(g >= 0 ? Qt::SizeAllCursor : (top ? Qt::PointingHandCursor : Qt::ArrowCursor));
            if (top) {
                if (const Body* b = doc_->project().find(top)) emit hintChanged(b->name);
            } else {
                emit hintChanged(QString());
            }
            update();
        } else if (alignMode_) {
            update();
        }
    }
}

void Viewport3D::mouseReleaseEvent(QMouseEvent* e) {
    if (drag_ == Drag::ContextPending && e->button() == Qt::RightButton) {
        const int top = pickTop(rayAt(e->position()), nullptr);
        if (top && !doc_->selection().count(top)) doc_->selectOnly(top);
        emit contextMenuRequested(e->globalPosition().toPoint());
    }
    if (drag_ == Drag::Rubber) {
        rubber_ = QRect();
        update();
    }
    if (drag_ == Drag::Orbit && pressedEmpty_ && !dragMoved_ && e->button() == Qt::LeftButton) doc_->clearSelection();
    pressedEmpty_ = false;
    drag_ = Drag::None;
    activeAxis_ = -1;
    unsetCursor();
    update();
}

void Viewport3D::zoomBy(double steps, const QPointF& focus) {
    const double factor = std::pow(0.88, steps);
    const Ray ray = rayAt(focus);
    double hitDistance = 0.0;
    Vec3 pivot;
    bool havePivot = false;
    if (pickTop(ray, &hitDistance) != 0 && hitDistance < kInf) {
        pivot = ray.origin + ray.direction * hitDistance;
        havePivot = true;
    } else {
        havePivot = intersectGround(ray, 0.0, &pivot);
    }
    const double previous = distance_;
    distance_ = std::clamp(distance_ * factor, 0.05, 1.0e6);
    if (havePivot) {
        const double applied = distance_ / previous;
        target_ = pivot + (target_ - pivot) * applied;
    }
    update();
}

void Viewport3D::wheelEvent(QWheelEvent* e) {
    double steps = e->angleDelta().y() / 120.0;
    if (e->modifiers() & Qt::ControlModifier) steps *= 1.0;
    if (steps != 0.0) zoomBy(steps, e->position());
    e->accept();
}

bool Viewport3D::event(QEvent* e) {
    if (e->type() == QEvent::NativeGesture) {
        auto* g = static_cast<QNativeGestureEvent*>(e);
        if (g->gestureType() == Qt::ZoomNativeGesture) {
            zoomBy(g->value() * 6.0, g->position());
            return true;
        }
    }
    return QOpenGLWidget::event(e);
}

void Viewport3D::keyPressEvent(QKeyEvent* e) {
    double step = snap_;
    if (e->modifiers() & Qt::ShiftModifier) step *= 10.0;
    Vec3 delta;
    switch (e->key()) {
    case Qt::Key_Left: delta.x = -step; break;
    case Qt::Key_Right: delta.x = step; break;
    case Qt::Key_Up: delta.y = step; break;
    case Qt::Key_Down: delta.y = -step; break;
    case Qt::Key_PageUp: delta.z = step; break;
    case Qt::Key_PageDown: delta.z = -step; break;
    case Qt::Key_F: fitSelection(); return;
    case Qt::Key_Home: fitAll(); return;
    case Qt::Key_1: setStandardView("front"); return;
    case Qt::Key_3: setStandardView("right"); return;
    case Qt::Key_7: setStandardView("top"); return;
    case Qt::Key_0: setStandardView("iso"); return;
    case Qt::Key_Escape:
        if (alignMode_) setAlignMode(false);
        else doc_->clearSelection();
        return;
    default:
        QOpenGLWidget::keyPressEvent(e);
        return;
    }
    if (!doc_->selection().empty()) doc_->translateSelection(delta, 3000000 + int(e->key()));
}

void Viewport3D::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasFormat(kShapeMime)) e->acceptProposedAction();
}

void Viewport3D::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasFormat(kShapeMime)) e->acceptProposedAction();
}

void Viewport3D::dropEvent(QDropEvent* e) {
    if (!e->mimeData()->hasFormat(kShapeMime)) return;
    const QString payload = QString::fromUtf8(e->mimeData()->data(kShapeMime));
    Vec3 point = {target_.x, target_.y, 0.0};
    Vec3 hit;
    if (intersectGround(rayAt(e->position()), 0.0, &hit)) point = hit;
    point.x = snapValue(point.x, snap_);
    point.y = snapValue(point.y, snap_);
    point.z = 0.0;
    if (payload.startsWith(QStringLiteral("primitive:"))) {
        bool ok = false;
        const PrimitiveKind kind = primitives::kindFromKey(payload.mid(10), &ok);
        if (ok) doc_->addPrimitive(kind, point);
    } else if (payload == QLatin1String("source:point")) {
        point.z = 5.0;
        doc_->addSource(BodyKind::PointSource, point);
    } else if (payload == QLatin1String("source:beam")) {
        point.z = 5.0;
        doc_->addSource(BodyKind::BeamSource, point);
    }
    e->acceptProposedAction();
    setFocus();
}

}
