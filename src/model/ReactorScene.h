#pragma once

#include <QColor>
#include <QString>
#include <QVector3D>
#include <cstdint>
#include <vector>

namespace keff {

enum class ReactorPart : int {
    FeedwaterLine = 0,
    SteamLine,
    ContainmentVessel,
    Pressurizer,
    SteamGenerator,
    Riser,
    PressureVessel,
    NeutronReflector,
    ReactorCore,
    TubeBundle,
    ControlRods,
    FuelAssembly,
    ReactorPool,
    ReactorBuilding,
    Count,
    None = 255
};

struct RasterMaterial {
    QColor base{200, 200, 200};
    float alpha = 1.0f;
    QColor emissive{0, 0, 0};
    float emissiveBase = 0.0f;
    float emissivePower = 0.0f;
    float specular = 0.15f;
    bool cutaway = false;
    float cutTop = 19.4f;
    bool pickable = true;
    int part = static_cast<int>(ReactorPart::None);
};

struct RasterVertex {
    QVector3D position;
    QVector3D normal;
};

struct RasterMesh {
    std::vector<RasterVertex> vertices;
    std::vector<uint32_t> indices;
    int material = 0;
    QVector3D offset;
};

class ReactorScene {
public:
    ReactorScene();

    const std::vector<RasterMaterial>& materials() const { return materials_; }
    const std::vector<RasterMesh>& opaque() const { return opaque_; }
    const std::vector<RasterMesh>& translucent() const { return translucent_; }

    void setRodInsertion(double insertion);
    double rodInsertion() const { return rodInsertion_; }
    double rodOffset() const { return rodOffset_; }
    int waterCapMaterial() const { return waterCapMaterial_; }
    int poolCapMaterial() const { return poolCapMaterial_; }

    static QString partName(ReactorPart part);
    static QColor partColor(ReactorPart part);

    static constexpr float cutawayTop() { return 19.4f; }
    static constexpr float cutawayDirX() { return 0.0f; }
    static constexpr float cutawayDirY() { return -1.0f; }
    static constexpr float cutawayHalfAngle() { return 1.22f; }
    static constexpr float coreBottom() { return 2.35f; }
    static constexpr float coreTop() { return 4.35f; }
    static constexpr float rodStroke() { return 2.6f; }
    static constexpr float waterTop() { return 16.9f; }
    static constexpr float rpvInnerRadius() { return 1.12f; }
    static constexpr float poolRadius() { return 5.2f; }
    static constexpr float poolTop() { return 24.5f; }
    static constexpr float poolBottom() { return -2.6f; }
    static constexpr float sceneBottom() { return -3.4f; }
    static constexpr float sceneTop() { return 29.2f; }

private:
    int addMaterial(const RasterMaterial& m);
    RasterMesh& newMesh(int material, bool translucent);

    std::vector<RasterMaterial> materials_;
    std::vector<RasterMesh> opaque_;
    std::vector<RasterMesh> translucent_;
    int rodMesh_ = -1;
    int rodTipMesh_ = -1;
    int waterCapMaterial_ = 0;
    int poolCapMaterial_ = 0;
    double rodInsertion_ = 0.3;
    double rodOffset_ = 0.0;
};

}
