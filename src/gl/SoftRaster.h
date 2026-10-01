#pragma once

#include <QImage>
#include <QPointF>
#include <QVector3D>
#include <cstdint>
#include <vector>

#include "model/ReactorScene.h"

namespace keff {

struct OrbitCamera {
    float yaw = 0.14f;
    float pitch = 0.16f;
    float distance = 54.0f;
    float zScale = 0.78f;
    QVector3D target{0.0f, 0.0f, 12.8f};
    float fovY = 0.52f;
};

struct ViewBasis {
    QVector3D eye;
    QVector3D right;
    QVector3D up;
    QVector3D forward;
};

ViewBasis makeViewBasis(const OrbitCamera& camera);
QPointF projectPoint(const OrbitCamera& camera, const QVector3D& world, int width, int height);
std::vector<RasterMesh> buildWaterCaps(const ReactorScene& scene, const OrbitCamera& camera);

struct RasterOptions {
    bool idsOnly = false;
    int width = 640;
    int height = 640;
    float power = 0.0f;
    int selectedPart = static_cast<int>(ReactorPart::None);
    int hoverPart = static_cast<int>(ReactorPart::None);
    bool cutaway = true;
    QColor backgroundTop{0x44, 0x47, 0x4c};
    QColor backgroundBottom{0x1c, 0x1d, 0x1f};
};

class SoftRaster {
public:
    QImage render(const ReactorScene& scene, const OrbitCamera& camera, const RasterOptions& options);

    const std::vector<uint8_t>& partIds() const { return ids_; }
    int imageWidth() const { return width_; }
    int imageHeight() const { return height_; }

    QPointF project(const QVector3D& world) const;

private:
    struct Prepared;

    int width_ = 0;
    int height_ = 0;
    OrbitCamera camera_;
    std::vector<float> depth_;
    std::vector<float> idDepth_;
    std::vector<uint8_t> ids_;
    std::vector<float> color_;
};

}
