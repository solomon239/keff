#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <QString>

#include "geometry/Region.h"

namespace keff {

enum class PrimitiveKind {
    Cuboid,
    Sphere,
    Cylinder,
    Cone,
    TriangularPrism,
    Hemisphere,
    Pyramid,
    HexagonalPrism,
    Tube,
    Mesh
};

constexpr int kPrimitiveKindCount = 9;

using ParamArray = std::array<double, 4>;

struct ParamSpec {
    QString label;
    double defaultValue;
    double minimum;
};

struct Mesh {
    std::vector<float> vertices;
    std::vector<std::uint32_t> indices;

    std::uint32_t addVertex(const Vec3& p, const Vec3& n);
    void addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& interior);
    void addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Vec3& interior);
    std::size_t vertexCount() const { return vertices.size() / 6; }
    Vec3 position(std::size_t i) const { return {vertices[i * 6], vertices[i * 6 + 1], vertices[i * 6 + 2]}; }
};

namespace primitives {

QString kindName(PrimitiveKind kind);
QString kindKey(PrimitiveKind kind);
PrimitiveKind kindFromKey(const QString& key, bool* ok = nullptr);
const std::vector<ParamSpec>& paramSpecs(PrimitiveKind kind);
ParamArray defaultParams(PrimitiveKind kind);
double localHeight(PrimitiveKind kind, const ParamArray& params);
Region localRegion(PrimitiveKind kind, const ParamArray& params);
Mesh localMesh(PrimitiveKind kind, const ParamArray& params);
Aabb localBounds(PrimitiveKind kind, const ParamArray& params);

}

}
