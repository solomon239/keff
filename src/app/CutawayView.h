#pragma once

#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QMatrix4x4>
#include <QOpenGLWidget>
#include <QVector3D>
#include <QVector>

#include <vector>

#include "app/Outline.h"
#include "core/Math.h"

namespace keff {

struct VoxelPick {
    bool valid = false;
    int ix = 0;
    int iy = 0;
    int iz = 0;
};

class CutawayView : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit CutawayView(QWidget* parent = nullptr);
    ~CutawayView() override;

    void setVolume(const QVector<float>& values, int nx, int ny, int nz, const Vec3& lo, const Vec3& hi, double rangeLow, double rangeHigh, bool logScale,
                   const QString& units);
    void clearVolume();
    void setCut(int axis, double position, bool keepUpper);
    void setStandardView(const QString& name);
    void alignToCut();
    QImage renderImage();
    void paintOverlay(QPainter& painter);
    bool hasVolume() const { return nx_ > 0; }
    int cutAxis() const { return cutAxis_; }
    void setOutlines(const std::vector<outline::Segment>& edges, const std::vector<outline::Segment>& section);
    void setOutlinesVisible(bool visible);
    bool outlinesVisible() const { return outlinesVisible_; }
    VoxelPick pickVoxel(const QPoint& position) const;
    void setPickedVoxel(const VoxelPick& pick);
    VoxelPick pickedVoxel() const { return picked_; }
    bool isVisiblePoint(const Vec3& point) const;

signals:
    void voxelPicked(int ix, int iy, int iz);
    void pickCleared();

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void resizeEvent(QResizeEvent* e) override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    QSize sizeHint() const override { return {620, 460}; }
    QSize minimumSizeHint() const override { return {260, 220}; }

private:
    void uploadVolume();
    void fitCamera();
    QMatrix4x4 viewMatrix() const;
    QMatrix4x4 projectionMatrix() const;
    QVector3D cameraPosition() const;
    QPointF project(const QVector3D& p) const;
    void drawOverlay(QPainter& painter);
    bool march(const QVector3D& origin, const QVector3D& direction, double limit, VoxelPick* hit) const;
    void drawOutlines(QPainter& painter);

    QVector<float> pending_;
    int nx_ = 0, ny_ = 0, nz_ = 0;
    Vec3 lo_{}, hi_{};
    double rangeLow_ = 0.0, rangeHigh_ = 1.0;
    bool log_ = false;
    QString units_;
    bool dirty_ = false;

    int cutAxis_ = -1;
    double cutPosition_ = 0.0;
    bool keepUpper_ = false;

    double yaw_ = -0.6;
    double pitch_ = 0.5;
    double distance_ = 100.0;
    QVector3D target_;
    QPoint lastMouse_;
    QPoint pressPos_;
    std::vector<outline::Segment> outlineEdges_;
    std::vector<outline::Segment> outlineSection_;
    bool outlinesVisible_ = false;
    VoxelPick picked_;

    QOpenGLShaderProgram program_;
    unsigned int texture_ = 0;
    unsigned int vao_ = 0;
    bool glReady_ = false;
    QWidget* overlay_ = nullptr;
};

}
