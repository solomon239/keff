#pragma once

#include <QMatrix4x4>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPoint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "app/Document.h"

namespace keff {

struct RenderItem {
    const Body* body = nullptr;
    int topId = 0;
    std::shared_ptr<const Mesh> mesh;
    Affine world;
    QColor color;
    bool hole = false;
    bool groupedHole = false;
    bool source = false;
    bool marker = false;
    std::vector<int> cutters;
    Aabb bounds;
    PrimitiveKind kind = PrimitiveKind::Cuboid;
    ParamArray params{};
};

struct GpuMesh {
    std::shared_ptr<const Mesh> keepAlive;
    unsigned vao = 0;
    unsigned vbo = 0;
    unsigned ebo = 0;
    int indexCount = 0;
};

struct Ray {
    Vec3 origin;
    Vec3 direction;
};

class Viewport3D : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit Viewport3D(Document* document, QWidget* parent = nullptr);
    ~Viewport3D() override;

    void setAlignMode(bool enabled);
    bool alignMode() const { return alignMode_; }
    double snapSize() const { return snap_; }
    void setSnapSize(double value);
    void fitAll();
    void fitSelection();
    void setStandardView(const QString& name);
    QImage renderImage();
    void paintOverlay(QPainter& painter);
    Vec3 viewCenterOnGround() const;
    QPointF screenPoint(const Vec3& p) const { return project(p); }
    double cameraYaw() const { return yaw_; }
    double cameraPitch() const { return pitch_; }
    double cameraDistance() const { return distance_; }
    Vec3 cameraTarget() const { return target_; }

signals:
    void contextMenuRequested(const QPoint& globalPos);
    void hintChanged(const QString& text);
    void snapChanged(double value);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;
    void resizeEvent(QResizeEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    bool event(QEvent* e) override;
    void keyPressEvent(QKeyEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    enum class Drag { None, Orbit, Pan, MoveAxis, MovePlane, Rubber, ContextPending };

    void buildItems();
    bool itemsBuilt_ = false;
    quint64 itemsRevision_ = 0;
    double itemsTime_ = 0.0;
    double itemsDistance_ = 0.0;
    const Project* itemsProject_ = nullptr;
    void gather(const Body& body, const Affine& parent, const std::vector<int>& cutters, int topId, const Body* owner);
    GpuMesh& gpuMesh(const std::shared_ptr<const Mesh>& mesh);
    void drawItem(const RenderItem& item, bool capPass, int cutterSkip, const RenderItem* solid);
    void drawLines(const std::vector<float>& data, GLenum mode);
    void drawBackground();
    void drawGrid();
    void drawSelectionBox(const Aabb& box);
    void drawGizmo();
    void setupClip(const RenderItem& item, int skipSlot);
    QColor colorFor(const Body& owner) const;

    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 projectionMatrix() const;
    Vec3 eye() const;
    Ray rayAt(const QPointF& pos) const;
    QPointF project(const Vec3& p, bool* visible = nullptr) const;
    int pickTop(const Ray& ray, double* distance) const;
    bool intersectGround(const Ray& ray, double z, Vec3* out) const;
    int hitGizmo(const QPointF& pos) const;
    int hitAlignDot(const QPointF& pos, int* axis, AlignEdge* edge) const;
    std::vector<std::pair<Vec3, int>> alignDots(std::vector<AlignEdge>* edges) const;
    Aabb currentSelectionBounds() const;
    double gizmoScale() const;
    void applyDragDelta(const Vec3& rawOffset);
    void clampCamera();
    void zoomBy(double steps, const QPointF& focus);

    Document* doc_;
    std::vector<RenderItem> items_;
    std::unordered_map<const Mesh*, GpuMesh> gpuMeshes_;
    std::unique_ptr<QOpenGLShaderProgram> meshProgram_;
    std::unique_ptr<QOpenGLShaderProgram> lineProgram_;
    std::unique_ptr<QOpenGLShaderProgram> bgProgram_;
    unsigned lineVao_ = 0;
    unsigned lineVbo_ = 0;
    unsigned bgVao_ = 0;

    Vec3 target_{0, 0, 5};
    double distance_ = 60.0;
    double yaw_ = -55.0;
    double pitch_ = 28.0;
    double snap_ = 1.0;
    int hoverTop_ = 0;
    int hoverGizmo_ = -1;
    int activeAxis_ = -1;
    bool alignMode_ = false;

    Drag drag_ = Drag::None;
    QPoint lastPos_;
    QPoint pressPos_;
    QRect rubber_;
    Vec3 dragStartBase_;
    Vec3 dragAnchor_;
    Vec3 dragApplied_;
    double dragAxisStart_ = 0.0;
    int dragSession_ = 0;
    int dragMergeId_ = 0;
    bool dragMoved_ = false;
    bool pressedEmpty_ = false;
    bool pressedOnSelected_ = false;
    int pressedTop_ = 0;
    std::set<int> pressSelection_;
    bool glReady_ = false;
    QWidget* overlay_ = nullptr;
    QMatrix4x4 cachedView_;
    QMatrix4x4 cachedProj_;
};

}
