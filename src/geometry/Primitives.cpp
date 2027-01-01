#include "geometry/Primitives.h"

namespace keff {

std::uint32_t Mesh::addVertex(const Vec3& p, const Vec3& n) {
    const std::uint32_t index = static_cast<std::uint32_t>(vertexCount());
    vertices.insert(vertices.end(), {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z),
                                     static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
    return index;
}

void Mesh::addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& interior) {
    Vec3 n = (b - a).cross(c - a);
    const Vec3 centroid = (a + b + c) / 3.0;
    const bool flip = n.dot(centroid - interior) < 0.0;
    n = n.normalized();
    if (flip) {
        n = -n;
        indices.push_back(addVertex(a, n));
        indices.push_back(addVertex(c, n));
        indices.push_back(addVertex(b, n));
    } else {
        indices.push_back(addVertex(a, n));
        indices.push_back(addVertex(b, n));
        indices.push_back(addVertex(c, n));
    }
}

void Mesh::addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Vec3& interior) {
    addTriangle(a, b, c, interior);
    addTriangle(a, c, d, interior);
}

namespace primitives {

namespace {

constexpr int kSegments = 64;
constexpr int kRings = 32;

struct KindInfo {
    PrimitiveKind kind;
    const char* key;
    const char* name;
    std::vector<ParamSpec> specs;
};

const std::vector<KindInfo>& table() {
    static const std::vector<KindInfo> info = {
        {PrimitiveKind::Cuboid, "cuboid", "Cuboid", {{"Width (X)", 10, 1e-5}, {"Depth (Y)", 10, 1e-5}, {"Height (Z)", 10, 1e-5}}},
        {PrimitiveKind::Sphere, "sphere", "Sphere", {{"Radius", 5, 1e-5}}},
        {PrimitiveKind::Cylinder, "cylinder", "Cylinder", {{"Radius", 5, 1e-5}, {"Height", 10, 1e-5}}},
        {PrimitiveKind::Cone, "cone", "Cone", {{"Base radius", 5, 1e-5}, {"Top radius", 0, 0}, {"Height", 10, 1e-5}}},
        {PrimitiveKind::TriangularPrism, "triangular_prism", "Triangular prism", {{"Base width (X)", 10, 1e-5}, {"Length (Y)", 10, 1e-5}, {"Height (Z)", 10, 1e-5}}},
        {PrimitiveKind::Hemisphere, "hemisphere", "Hemisphere", {{"Radius", 5, 1e-5}}},
        {PrimitiveKind::Pyramid, "pyramid", "Pyramid", {{"Base width (X)", 10, 1e-5}, {"Base depth (Y)", 10, 1e-5}, {"Height (Z)", 10, 1e-5}}},
        {PrimitiveKind::HexagonalPrism, "hexagonal_prism", "Hexagonal prism", {{"Corner radius", 5, 1e-5}, {"Height", 10, 1e-5}}},
        {PrimitiveKind::Tube, "tube", "Tube", {{"Outer radius", 5, 2e-5}, {"Inner radius", 3, 1e-5}, {"Height", 10, 1e-5}}},
        {PrimitiveKind::Mesh, "mesh", "Imported solid", {{"Scale factor", 1, 1e-9}}},
    };
    return info;
}

const KindInfo& info(PrimitiveKind kind) { return table()[static_cast<std::size_t>(kind)]; }

Region box(double hx, double hy, double z0, double z1) {
    return Region::intersection({Region::halfspace({1, 0, 0}, hx), Region::halfspace({-1, 0, 0}, hx),
                                 Region::halfspace({0, 1, 0}, hy), Region::halfspace({0, -1, 0}, hy),
                                 Region::halfspace({0, 0, 1}, z1), Region::halfspace({0, 0, -1}, -z0)});
}

Vec3 ring(double radius, double angle, double z) { return {radius * std::cos(angle), radius * std::sin(angle), z}; }

void addLateral(Mesh& mesh, double r0, double r1, double h, bool inward) {
    for (int i = 0; i < kSegments; ++i) {
        const double a0 = 2.0 * kPi * i / kSegments;
        const double a1 = 2.0 * kPi * (i + 1) / kSegments;
        const Vec3 b0 = ring(r0, a0, 0.0), b1 = ring(r0, a1, 0.0);
        const Vec3 t0 = ring(r1, a0, h), t1 = ring(r1, a1, h);
        auto normalAt = [&](double a) {
            Vec3 n = Vec3{std::cos(a) * h, std::sin(a) * h, r0 - r1}.normalized();
            return inward ? -n : n;
        };
        const std::uint32_t v0 = mesh.addVertex(b0, normalAt(a0));
        const std::uint32_t v1 = mesh.addVertex(b1, normalAt(a1));
        const std::uint32_t v2 = mesh.addVertex(t1, normalAt(a1));
        const std::uint32_t v3 = mesh.addVertex(t0, normalAt(a0));
        if (inward) {
            mesh.indices.insert(mesh.indices.end(), {v0, v2, v1, v0, v3, v2});
        } else {
            mesh.indices.insert(mesh.indices.end(), {v0, v1, v2, v0, v2, v3});
        }
    }
}

void addDisc(Mesh& mesh, double radius, double z, bool up) {
    const Vec3 n{0, 0, up ? 1.0 : -1.0};
    const std::uint32_t center = mesh.addVertex({0, 0, z}, n);
    for (int i = 0; i < kSegments; ++i) {
        const double a0 = 2.0 * kPi * i / kSegments;
        const double a1 = 2.0 * kPi * (i + 1) / kSegments;
        const std::uint32_t v0 = mesh.addVertex(ring(radius, a0, z), n);
        const std::uint32_t v1 = mesh.addVertex(ring(radius, a1, z), n);
        if (up) {
            mesh.indices.insert(mesh.indices.end(), {center, v0, v1});
        } else {
            mesh.indices.insert(mesh.indices.end(), {center, v1, v0});
        }
    }
}

void addAnnulus(Mesh& mesh, double outer, double inner, double z, bool up) {
    const Vec3 n{0, 0, up ? 1.0 : -1.0};
    for (int i = 0; i < kSegments; ++i) {
        const double a0 = 2.0 * kPi * i / kSegments;
        const double a1 = 2.0 * kPi * (i + 1) / kSegments;
        const std::uint32_t o0 = mesh.addVertex(ring(outer, a0, z), n);
        const std::uint32_t o1 = mesh.addVertex(ring(outer, a1, z), n);
        const std::uint32_t i1 = mesh.addVertex(ring(inner, a1, z), n);
        const std::uint32_t i0 = mesh.addVertex(ring(inner, a0, z), n);
        if (up) {
            mesh.indices.insert(mesh.indices.end(), {o0, o1, i1, o0, i1, i0});
        } else {
            mesh.indices.insert(mesh.indices.end(), {o0, i1, o1, o0, i0, i1});
        }
    }
}

void addSphereShell(Mesh& mesh, double radius, const Vec3& center, double maxPolar) {
    const int rings = std::max(4, static_cast<int>(kRings * maxPolar / kPi));
    for (int r = 0; r < rings; ++r) {
        const double p0 = maxPolar * r / rings;
        const double p1 = maxPolar * (r + 1) / rings;
        for (int s = 0; s < kSegments; ++s) {
            const double a0 = 2.0 * kPi * s / kSegments;
            const double a1 = 2.0 * kPi * (s + 1) / kSegments;
            auto dir = [](double polar, double az) {
                return Vec3{std::sin(polar) * std::cos(az), std::sin(polar) * std::sin(az), std::cos(polar)};
            };
            const Vec3 d00 = dir(p0, a0), d01 = dir(p0, a1), d10 = dir(p1, a0), d11 = dir(p1, a1);
            const std::uint32_t v00 = mesh.addVertex(center + d00 * radius, d00);
            const std::uint32_t v01 = mesh.addVertex(center + d01 * radius, d01);
            const std::uint32_t v10 = mesh.addVertex(center + d10 * radius, d10);
            const std::uint32_t v11 = mesh.addVertex(center + d11 * radius, d11);
            mesh.indices.insert(mesh.indices.end(), {v00, v10, v11, v00, v11, v01});
        }
    }
}

}

QString kindName(PrimitiveKind kind) { return QString::fromLatin1(info(kind).name); }
QString kindKey(PrimitiveKind kind) { return QString::fromLatin1(info(kind).key); }

PrimitiveKind kindFromKey(const QString& key, bool* ok) {
    for (const KindInfo& entry : table()) {
        if (key == QLatin1String(entry.key)) {
            if (ok) *ok = true;
            return entry.kind;
        }
    }
    if (ok) *ok = false;
    return PrimitiveKind::Cuboid;
}

const std::vector<ParamSpec>& paramSpecs(PrimitiveKind kind) { return info(kind).specs; }

ParamArray defaultParams(PrimitiveKind kind) {
    ParamArray p{};
    const auto& specs = paramSpecs(kind);
    for (std::size_t i = 0; i < specs.size() && i < p.size(); ++i) p[i] = specs[i].defaultValue;
    return p;
}

double localHeight(PrimitiveKind kind, const ParamArray& p) {
    switch (kind) {
    case PrimitiveKind::Cuboid:
    case PrimitiveKind::TriangularPrism:
    case PrimitiveKind::Pyramid:
        return p[2];
    case PrimitiveKind::Sphere:
        return 2.0 * p[0];
    case PrimitiveKind::Cylinder:
    case PrimitiveKind::HexagonalPrism:
        return p[1];
    case PrimitiveKind::Cone:
    case PrimitiveKind::Tube:
        return p[2];
    case PrimitiveKind::Hemisphere:
        return p[0];
    }
    return 0.0;
}

Aabb localBounds(PrimitiveKind kind, const ParamArray& p) {
    Aabb b;
    const double h = localHeight(kind, p);
    switch (kind) {
    case PrimitiveKind::Cuboid:
    case PrimitiveKind::TriangularPrism:
    case PrimitiveKind::Pyramid:
        b.expand({-p[0] / 2, -p[1] / 2, 0});
        b.expand({p[0] / 2, p[1] / 2, h});
        break;
    case PrimitiveKind::Sphere:
    case PrimitiveKind::Hemisphere:
        b.expand({-p[0], -p[0], 0});
        b.expand({p[0], p[0], h});
        break;
    case PrimitiveKind::Cylinder:
        b.expand({-p[0], -p[0], 0});
        b.expand({p[0], p[0], h});
        break;
    case PrimitiveKind::Cone: {
        const double r = std::max(p[0], p[1]);
        b.expand({-r, -r, 0});
        b.expand({r, r, h});
        break;
    }
    case PrimitiveKind::HexagonalPrism:
        b.expand({-p[0], -p[0] * std::cos(kPi / 6), 0});
        b.expand({p[0], p[0] * std::cos(kPi / 6), h});
        break;
    case PrimitiveKind::Tube:
        b.expand({-p[0], -p[0], 0});
        b.expand({p[0], p[0], h});
        break;
    }
    return b;
}

Region localRegion(PrimitiveKind kind, const ParamArray& p) {
    const Vec3 up{0, 0, 1};
    switch (kind) {
    case PrimitiveKind::Cuboid:
        return box(p[0] / 2, p[1] / 2, 0, p[2]);
    case PrimitiveKind::Sphere:
        return Region::leaf(Surface::sphere({0, 0, p[0]}, p[0]), -1);
    case PrimitiveKind::Cylinder:
        return Region::intersection({Region::leaf(Surface::cylinder({0, 0, 0}, up, p[0]), -1),
                                     Region::halfspace(up, p[1]), Region::halfspace(-up, 0)});
    case PrimitiveKind::Cone: {
        const double r1 = p[0], r2 = p[1], h = p[2];
        if (std::abs(r1 - r2) < 1e-12 * std::max(r1, 1.0))
            return localRegion(PrimitiveKind::Cylinder, {r1, h, 0, 0});
        const double apex = r1 * h / (r1 - r2);
        const double slope = (r1 - r2) / h;
        return Region::intersection({Region::leaf(Surface::cone({0, 0, apex}, up, slope * slope), -1),
                                     Region::halfspace(up, h), Region::halfspace(-up, 0)});
    }
    case PrimitiveKind::TriangularPrism: {
        const double w = p[0], d = p[1], h = p[2];
        return Region::intersection({Region::halfspace({-h, 0, w / 2}, h * w / 2), Region::halfspace({h, 0, w / 2}, h * w / 2),
                                     Region::halfspace(-up, 0), Region::halfspace({0, 1, 0}, d / 2),
                                     Region::halfspace({0, -1, 0}, d / 2)});
    }
    case PrimitiveKind::Hemisphere:
        return Region::intersection({Region::leaf(Surface::sphere({0, 0, 0}, p[0]), -1), Region::halfspace(-up, 0)});
    case PrimitiveKind::Pyramid: {
        const double w = p[0], d = p[1], h = p[2];
        return Region::intersection({Region::halfspace({h, 0, w / 2}, h * w / 2), Region::halfspace({-h, 0, w / 2}, h * w / 2),
                                     Region::halfspace({0, h, d / 2}, h * d / 2), Region::halfspace({0, -h, d / 2}, h * d / 2),
                                     Region::halfspace(-up, 0)});
    }
    case PrimitiveKind::HexagonalPrism: {
        std::vector<Region> parts;
        const double flat = p[0] * std::cos(kPi / 6);
        for (int k = 0; k < 6; ++k) {
            const double a = kPi / 6 + k * kPi / 3;
            parts.push_back(Region::halfspace({std::cos(a), std::sin(a), 0}, flat));
        }
        parts.push_back(Region::halfspace(up, p[1]));
        parts.push_back(Region::halfspace(-up, 0));
        return Region::intersection(std::move(parts));
    }
    case PrimitiveKind::Tube:
        return Region::intersection({Region::leaf(Surface::cylinder({0, 0, 0}, up, p[0]), -1),
                                     Region::complement(Region::leaf(Surface::cylinder({0, 0, 0}, up, p[1]), -1)),
                                     Region::halfspace(up, p[2]), Region::halfspace(-up, 0)});
    }
    return {};
}

Mesh localMesh(PrimitiveKind kind, const ParamArray& p) {
    Mesh mesh;
    const double h = localHeight(kind, p);
    switch (kind) {
    case PrimitiveKind::Cuboid: {
        const double hx = p[0] / 2, hy = p[1] / 2;
        const Vec3 in{0, 0, h / 2};
        const Vec3 c[8] = {{-hx, -hy, 0}, {hx, -hy, 0}, {hx, hy, 0}, {-hx, hy, 0},
                           {-hx, -hy, h}, {hx, -hy, h}, {hx, hy, h}, {-hx, hy, h}};
        mesh.addQuad(c[0], c[1], c[2], c[3], in);
        mesh.addQuad(c[4], c[5], c[6], c[7], in);
        mesh.addQuad(c[0], c[1], c[5], c[4], in);
        mesh.addQuad(c[1], c[2], c[6], c[5], in);
        mesh.addQuad(c[2], c[3], c[7], c[6], in);
        mesh.addQuad(c[3], c[0], c[4], c[7], in);
        break;
    }
    case PrimitiveKind::Sphere:
        addSphereShell(mesh, p[0], {0, 0, p[0]}, kPi);
        break;
    case PrimitiveKind::Hemisphere:
        addSphereShell(mesh, p[0], {0, 0, 0}, kPi / 2);
        addDisc(mesh, p[0], 0.0, false);
        break;
    case PrimitiveKind::Cylinder:
        addLateral(mesh, p[0], p[0], p[1], false);
        addDisc(mesh, p[0], 0.0, false);
        addDisc(mesh, p[0], p[1], true);
        break;
    case PrimitiveKind::Cone:
        addLateral(mesh, p[0], p[1], p[2], false);
        addDisc(mesh, p[0], 0.0, false);
        if (p[1] > 0.0) addDisc(mesh, p[1], p[2], true);
        break;
    case PrimitiveKind::Tube:
        addLateral(mesh, p[0], p[0], p[2], false);
        addLateral(mesh, p[1], p[1], p[2], true);
        addAnnulus(mesh, p[0], p[1], 0.0, false);
        addAnnulus(mesh, p[0], p[1], p[2], true);
        break;
    case PrimitiveKind::TriangularPrism: {
        const double hx = p[0] / 2, hy = p[1] / 2;
        const Vec3 in{0, 0, h / 3};
        const Vec3 a0{-hx, -hy, 0}, b0{hx, -hy, 0}, t0{0, -hy, h};
        const Vec3 a1{-hx, hy, 0}, b1{hx, hy, 0}, t1{0, hy, h};
        mesh.addTriangle(a0, b0, t0, in);
        mesh.addTriangle(a1, b1, t1, in);
        mesh.addQuad(a0, b0, b1, a1, in);
        mesh.addQuad(a0, t0, t1, a1, in);
        mesh.addQuad(b0, t0, t1, b1, in);
        break;
    }
    case PrimitiveKind::Pyramid: {
        const double hx = p[0] / 2, hy = p[1] / 2;
        const Vec3 in{0, 0, h / 4};
        const Vec3 c0{-hx, -hy, 0}, c1{hx, -hy, 0}, c2{hx, hy, 0}, c3{-hx, hy, 0}, apex{0, 0, h};
        mesh.addQuad(c0, c1, c2, c3, in);
        mesh.addTriangle(c0, c1, apex, in);
        mesh.addTriangle(c1, c2, apex, in);
        mesh.addTriangle(c2, c3, apex, in);
        mesh.addTriangle(c3, c0, apex, in);
        break;
    }
    case PrimitiveKind::HexagonalPrism: {
        const Vec3 in{0, 0, h / 2};
        for (int k = 0; k < 6; ++k) {
            const double a0 = k * kPi / 3, a1 = (k + 1) * kPi / 3;
            const Vec3 b0 = ring(p[0], a0, 0), b1 = ring(p[0], a1, 0);
            const Vec3 t0 = ring(p[0], a0, h), t1 = ring(p[0], a1, h);
            mesh.addQuad(b0, b1, t1, t0, in);
            mesh.addTriangle({0, 0, 0}, b0, b1, in);
            mesh.addTriangle({0, 0, h}, t0, t1, in);
        }
        break;
    }
    }
    return mesh;
}

}

}
