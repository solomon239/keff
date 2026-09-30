#include "model/ReactorScene.h"

#include <algorithm>
#include <cmath>

namespace keff {

namespace {

constexpr float kPi = 3.14159265358979f;

using V3 = QVector3D;

struct Builder {
    RasterMesh& mesh;

    uint32_t add(const V3& p, const V3& n) {
        mesh.vertices.push_back({p, n.normalized()});
        return static_cast<uint32_t>(mesh.vertices.size() - 1);
    }
    void tri(uint32_t a, uint32_t b, uint32_t c) {
        mesh.indices.push_back(a);
        mesh.indices.push_back(b);
        mesh.indices.push_back(c);
    }
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        tri(a, b, c);
        tri(a, c, d);
    }

    void cylinder(float cx, float cy, float r, float z0, float z1, int seg, float a0 = 0.0f, float a1 = 2.0f * kPi, bool capBottom = false, bool capTop = false) {
        const int n = std::max(3, seg);
        const int rows = std::max(1, static_cast<int>(std::ceil(std::fabs(z1 - z0) / 0.9f)));
        const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
        for (int j = 0; j <= rows; ++j) {
            const float z = z0 + (z1 - z0) * static_cast<float>(j) / rows;
            for (int i = 0; i <= n; ++i) {
                const float a = a0 + (a1 - a0) * static_cast<float>(i) / n;
                const float c = std::cos(a), s = std::sin(a);
                add({cx + r * c, cy + r * s, z}, {c, s, 0});
            }
        }
        for (int j = 0; j < rows; ++j)
            for (int i = 0; i < n; ++i) {
                const uint32_t b = first + static_cast<uint32_t>(j * (n + 1) + i);
                quad(b, b + 1, b + static_cast<uint32_t>(n + 2), b + static_cast<uint32_t>(n + 1));
            }
        if (capBottom) disc(cx, cy, r, z0, false, seg);
        if (capTop) disc(cx, cy, r, z1, true, seg);
    }

    void disc(float cx, float cy, float r, float z, bool up, int seg) {
        const int n = std::max(3, seg);
        const V3 normal(0, 0, up ? 1.0f : -1.0f);
        const uint32_t center = add({cx, cy, z}, normal);
        const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
        for (int i = 0; i <= n; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / n;
            add({cx + r * std::cos(a), cy + r * std::sin(a), z}, normal);
        }
        for (int i = 0; i < n; ++i) {
            if (up) tri(center, first + i, first + i + 1);
            else tri(center, first + i + 1, first + i);
        }
    }

    void ring(float r0, float r1, float z, bool up, int seg) {
        const int n = std::max(3, seg);
        const V3 normal(0, 0, up ? 1.0f : -1.0f);
        const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
        for (int i = 0; i <= n; ++i) {
            const float a = 2.0f * kPi * static_cast<float>(i) / n;
            const float c = std::cos(a), s = std::sin(a);
            add({r0 * c, r0 * s, z}, normal);
            add({r1 * c, r1 * s, z}, normal);
        }
        for (int i = 0; i < n; ++i) {
            const uint32_t b = first + static_cast<uint32_t>(2 * i);
            if (up) quad(b, b + 1, b + 3, b + 2);
            else quad(b, b + 2, b + 3, b + 1);
        }
    }

    void revolve(const std::vector<std::pair<float, float>>& coarse, int seg, float a0 = 0.0f, float a1 = 2.0f * kPi) {
        std::vector<std::pair<float, float>> profile;
        for (size_t k = 0; k + 1 < coarse.size(); ++k) {
            const float dr = coarse[k + 1].first - coarse[k].first, dz = coarse[k + 1].second - coarse[k].second;
            const int parts = std::max(1, static_cast<int>(std::ceil(std::sqrt(dr * dr + dz * dz) / 0.9f)));
            for (int p = 0; p < parts; ++p) {
                const float t = static_cast<float>(p) / parts;
                profile.push_back({coarse[k].first + dr * t, coarse[k].second + dz * t});
            }
        }
        profile.push_back(coarse.back());
        const int rows = static_cast<int>(profile.size());
        const int n = std::max(3, seg);
        const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
        for (int j = 0; j < rows; ++j) {
            const float r = profile[j].first, z = profile[j].second;
            float dr, dz;
            if (j == 0) { dr = profile[1].first - r; dz = profile[1].second - z; }
            else if (j == rows - 1) { dr = r - profile[j - 1].first; dz = z - profile[j - 1].second; }
            else { dr = profile[j + 1].first - profile[j - 1].first; dz = profile[j + 1].second - profile[j - 1].second; }
            const float nr = dz, nz = -dr;
            for (int i = 0; i <= n; ++i) {
                const float a = a0 + (a1 - a0) * static_cast<float>(i) / n;
                const float c = std::cos(a), s = std::sin(a);
                add({r * c, r * s, z}, {nr * c, nr * s, nz});
            }
        }
        for (int j = 0; j + 1 < rows; ++j)
            for (int i = 0; i < n; ++i) {
                const uint32_t a = first + static_cast<uint32_t>(j * (n + 1) + i);
                const uint32_t b = a + 1;
                const uint32_t c = a + static_cast<uint32_t>(n + 1);
                const uint32_t d = c + 1;
                quad(a, b, d, c);
            }
    }

    void box(const V3& lo, const V3& hi) {
        const float x0 = lo.x(), y0 = lo.y(), z0 = lo.z(), x1 = hi.x(), y1 = hi.y(), z1 = hi.z();
        auto face = [&](V3 a, V3 b, V3 c, V3 d, V3 n) {
            const uint32_t ia = add(a, n), ib = add(b, n), ic = add(c, n), id = add(d, n);
            quad(ia, ib, ic, id);
        };
        face({x0, y0, z0}, {x0, y1, z0}, {x0, y1, z1}, {x0, y0, z1}, {-1, 0, 0});
        face({x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}, {1, 0, 0});
        face({x0, y0, z0}, {x0, y0, z1}, {x1, y0, z1}, {x1, y0, z0}, {0, -1, 0});
        face({x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}, {0, 1, 0});
        face({x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {0, 0, -1});
        face({x0, y0, z1}, {x0, y1, z1}, {x1, y1, z1}, {x1, y0, z1}, {0, 0, 1});
    }

    void sphere(const V3& c, float r, int seg, int rings) {
        std::vector<std::pair<float, float>> prof;
        for (int j = 0; j <= rings; ++j) {
            const float t = kPi * static_cast<float>(j) / rings;
            prof.push_back({std::max(1e-4f, r * std::sin(t)), -r * std::cos(t)});
        }
        const uint32_t before = static_cast<uint32_t>(mesh.vertices.size());
        revolve(prof, seg);
        for (size_t i = before; i < mesh.vertices.size(); ++i) mesh.vertices[i].position += c;
    }

    void sweep(const std::vector<V3>& path, float radius, int seg) {
        if (path.size() < 2) return;
        const int n = std::max(3, seg);
        std::vector<V3> tangents(path.size());
        for (size_t i = 0; i < path.size(); ++i) {
            V3 t;
            if (i == 0) t = path[1] - path[0];
            else if (i + 1 == path.size()) t = path[i] - path[i - 1];
            else t = (path[i + 1] - path[i - 1]);
            tangents[i] = t.normalized();
        }
        V3 u = std::fabs(tangents[0].z()) > 0.9f ? V3(1, 0, 0) : V3(0, 0, 1);
        u = V3::crossProduct(tangents[0], u).normalized();
        const uint32_t first = static_cast<uint32_t>(mesh.vertices.size());
        for (size_t i = 0; i < path.size(); ++i) {
            V3 w = V3::crossProduct(tangents[i], u);
            if (w.lengthSquared() < 1e-6f) w = V3(1, 0, 0);
            w.normalize();
            u = V3::crossProduct(w, tangents[i]).normalized();
            for (int k = 0; k <= n; ++k) {
                const float a = 2.0f * kPi * static_cast<float>(k) / n;
                const V3 nrm = u * std::cos(a) + w * std::sin(a);
                add(path[i] + nrm * radius, nrm);
            }
        }
        for (size_t i = 0; i + 1 < path.size(); ++i)
            for (int k = 0; k < n; ++k) {
                const uint32_t a = first + static_cast<uint32_t>(i * (n + 1) + k);
                const uint32_t c = a + static_cast<uint32_t>(n + 1);
                quad(a, a + 1, c + 1, c);
            }
    }
};

std::vector<V3> roundedPath(const std::vector<V3>& pts, float radius, int steps) {
    std::vector<V3> out;
    if (pts.size() < 3) return pts;
    out.push_back(pts.front());
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        const V3 p = pts[i];
        const V3 d0 = (p - pts[i - 1]);
        const V3 d1 = (pts[i + 1] - p);
        const float r0 = std::min(radius, d0.length() * 0.5f);
        const float r1 = std::min(radius, d1.length() * 0.5f);
        const V3 a = p - d0.normalized() * r0;
        const V3 b = p + d1.normalized() * r1;
        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / steps;
            out.push_back((1 - t) * (1 - t) * a + 2 * (1 - t) * t * p + t * t * b);
        }
    }
    out.push_back(pts.back());
    return out;
}

}

QString ReactorScene::partName(ReactorPart part) {
    switch (part) {
    case ReactorPart::FeedwaterLine: return QStringLiteral("Feedwater line");
    case ReactorPart::SteamLine: return QStringLiteral("Steam line");
    case ReactorPart::ContainmentVessel: return QStringLiteral("Containment vessel");
    case ReactorPart::Pressurizer: return QStringLiteral("Pressurizer");
    case ReactorPart::SteamGenerator: return QStringLiteral("Steam generator");
    case ReactorPart::Riser: return QStringLiteral("Riser");
    case ReactorPart::PressureVessel: return QStringLiteral("Reactor pressure vessel");
    case ReactorPart::NeutronReflector: return QStringLiteral("Neutron reflector");
    case ReactorPart::ReactorCore: return QStringLiteral("Reactor core");
    case ReactorPart::TubeBundle: return QStringLiteral("Heat-exchange tube bundle");
    case ReactorPart::ControlRods: return QStringLiteral("Control rods");
    case ReactorPart::FuelAssembly: return QStringLiteral("Fuel assembly");
    case ReactorPart::ReactorPool: return QStringLiteral("Reactor pool");
    case ReactorPart::ReactorBuilding: return QStringLiteral("Reactor building");
    default: return QString();
    }
}

QColor ReactorScene::partColor(ReactorPart part) {
    switch (part) {
    case ReactorPart::FeedwaterLine: return QColor(0x4f, 0xa3, 0xe0);
    case ReactorPart::SteamLine: return QColor(0xe0, 0x7a, 0x3c);
    case ReactorPart::ContainmentVessel: return QColor(0x7f, 0x9a, 0xb3);
    case ReactorPart::Pressurizer: return QColor(0xd9, 0x5c, 0x5c);
    case ReactorPart::SteamGenerator: return QColor(0xb0, 0x8a, 0xd8);
    case ReactorPart::Riser: return QColor(0x4f, 0xd0, 0xd8);
    case ReactorPart::PressureVessel: return QColor(0x6f, 0x8f, 0xc8);
    case ReactorPart::NeutronReflector: return QColor(0xb8, 0xbf, 0xc7);
    case ReactorPart::ReactorCore: return QColor(0x5b, 0xb9, 0x74);
    case ReactorPart::TubeBundle: return QColor(0x8f, 0xb4, 0xd0);
    case ReactorPart::ControlRods: return QColor(0xf0, 0x5a, 0x4a);
    case ReactorPart::FuelAssembly: return QColor(0xe8, 0xc5, 0x4a);
    case ReactorPart::ReactorPool: return QColor(0x3f, 0x9b, 0xe6);
    case ReactorPart::ReactorBuilding: return QColor(0xa0, 0xa4, 0xab);
    default: return QColor(160, 160, 160);
    }
}

int ReactorScene::addMaterial(const RasterMaterial& m) {
    materials_.push_back(m);
    return static_cast<int>(materials_.size() - 1);
}

RasterMesh& ReactorScene::newMesh(int material, bool translucent) {
    auto& list = translucent ? translucent_ : opaque_;
    list.emplace_back();
    list.back().material = material;
    return list.back();
}

void ReactorScene::setRodInsertion(double insertion) {
    rodInsertion_ = std::clamp(insertion, 0.0, 1.0);
    rodOffset_ = (1.0 - rodInsertion_) * rodStroke();
    const QVector3D off(0, 0, static_cast<float>(rodOffset_));
    if (rodMesh_ >= 0) opaque_[static_cast<size_t>(rodMesh_)].offset = off;
    if (rodTipMesh_ >= 0) opaque_[static_cast<size_t>(rodTipMesh_)].offset = off;
}

ReactorScene::ReactorScene() {
    opaque_.reserve(64);
    translucent_.reserve(32);
    auto part = [](ReactorPart p) { return static_cast<int>(p); };

    RasterMaterial m;

    m = {};
    m.base = QColor(0x8f, 0xa9, 0xc0);
    m.specular = 0.3f;
    m.cutaway = true;
    m.part = part(ReactorPart::ContainmentVessel);
    const int matContainment = addMaterial(m);

    m = {};
    m.base = QColor(0x2e, 0x33, 0x3a);
    m.specular = 0.35f;
    m.part = part(ReactorPart::ContainmentVessel);
    const int matDark = addMaterial(m);

    m = {};
    m.base = QColor(0x6f, 0x8f, 0xc8);
    m.alpha = 0.42f;
    m.specular = 0.4f;
    m.cutaway = true;
    m.part = part(ReactorPart::PressureVessel);
    const int matRpv = addMaterial(m);

    m = {};
    m.base = QColor(0x40, 0xd8, 0xf0);
    m.alpha = 0.20f;
    m.emissive = QColor(0x20, 0xc0, 0xe8);
    m.emissiveBase = 0.25f;
    m.emissivePower = 0.55f;
    m.pickable = false;
    m.cutaway = true;
    m.part = part(ReactorPart::None);
    const int matWaterWall = addMaterial(m);

    m = {};
    m.base = QColor(0x40, 0xd8, 0xf0);
    m.alpha = 0.22f;
    m.emissive = QColor(0x20, 0xc0, 0xe8);
    m.emissiveBase = 0.3f;
    m.emissivePower = 0.6f;
    m.pickable = false;
    m.part = part(ReactorPart::None);
    const int matWaterCap = addMaterial(m);
    waterCapMaterial_ = matWaterCap;

    m = {};
    m.base = QColor(0x9a, 0xb5, 0xc9);
    m.alpha = 0.38f;
    m.specular = 0.5f;
    m.emissive = QColor(0x30, 0xd0, 0xe0);
    m.emissiveBase = 0.1f;
    m.emissivePower = 0.35f;
    m.part = part(ReactorPart::Riser);
    const int matRiser = addMaterial(m);

    m = {};
    m.base = QColor(0xb8, 0xbf, 0xc7);
    m.specular = 0.55f;
    m.cutaway = true;
    m.part = part(ReactorPart::NeutronReflector);
    const int matReflector = addMaterial(m);

    m = {};
    m.base = QColor(0x70, 0xe8, 0xa0);
    m.alpha = 0.16f;
    m.emissive = QColor(0x50, 0xf0, 0xd0);
    m.emissiveBase = 0.25f;
    m.emissivePower = 0.9f;
    m.part = part(ReactorPart::ReactorCore);
    const int matCoreGlow = addMaterial(m);

    m = {};
    m.base = QColor(0xc8, 0xc0, 0xa0);
    m.specular = 0.35f;
    m.part = part(ReactorPart::FuelAssembly);
    const int matFuelRod = addMaterial(m);

    m = {};
    m.base = QColor(0x8a, 0x90, 0x98);
    m.specular = 0.45f;
    m.part = part(ReactorPart::FuelAssembly);
    const int matFuelFrame = addMaterial(m);

    m = {};
    m.base = QColor(0x34, 0x36, 0x3c);
    m.specular = 0.5f;
    m.part = part(ReactorPart::ControlRods);
    const int matRod = addMaterial(m);

    m = {};
    m.base = QColor(0xe8, 0x5a, 0x3c);
    m.specular = 0.4f;
    m.part = part(ReactorPart::ControlRods);
    const int matRodTip = addMaterial(m);

    m = {};
    m.base = QColor(0xc9, 0xa9, 0x78);
    m.specular = 0.55f;
    m.cutaway = true;
    m.part = part(ReactorPart::FeedwaterLine);
    const int matFeed = addMaterial(m);

    m = {};
    m.base = QColor(0xc9, 0xa9, 0x78);
    m.specular = 0.55f;
    m.cutaway = true;
    m.part = part(ReactorPart::SteamLine);
    const int matSteam = addMaterial(m);

    m = {};
    m.base = QColor(0xc9, 0xa9, 0x78);
    m.specular = 0.55f;
    m.part = part(ReactorPart::FeedwaterLine);
    const int matFeedTop = addMaterial(m);

    m = {};
    m.base = QColor(0xc9, 0xa9, 0x78);
    m.specular = 0.55f;
    m.part = part(ReactorPart::SteamLine);
    const int matSteamTop = addMaterial(m);

    m = {};
    m.base = QColor(0x9c, 0xa7, 0xb4);
    m.specular = 0.6f;
    m.cutaway = true;
    m.part = part(ReactorPart::SteamGenerator);
    const int matHeader = addMaterial(m);

    m = {};
    m.base = QColor(0x4a, 0x52, 0x5c);
    m.alpha = 0.6f;
    m.cutaway = true;
    m.part = part(ReactorPart::SteamGenerator);
    const int matShroud = addMaterial(m);

    m = {};
    m.base = QColor(0xa6, 0xb8, 0xc6);
    m.specular = 0.5f;
    m.cutaway = true;
    m.part = part(ReactorPart::TubeBundle);
    const int matTube = addMaterial(m);

    m = {};
    m.base = QColor(0xf0, 0x8a, 0x3c);
    m.emissive = QColor(0xff, 0x70, 0x20);
    m.emissiveBase = 0.15f;
    m.emissivePower = 0.6f;
    m.part = part(ReactorPart::Pressurizer);
    const int matHeater = addMaterial(m);

    m = {};
    m.base = QColor(0x78, 0x84, 0x90);
    m.specular = 0.4f;
    m.cutaway = true;
    m.part = part(ReactorPart::Pressurizer);
    const int matBaffle = addMaterial(m);

    m = {};
    m.base = QColor(0xe8, 0xf0, 0xf8);
    m.alpha = 0.28f;
    m.emissive = QColor(0xff, 0xd0, 0xa0);
    m.emissiveBase = 0.1f;
    m.emissivePower = 0.25f;
    m.cutaway = true;
    m.part = part(ReactorPart::Pressurizer);
    const int matSteamSpace = addMaterial(m);

    m = {};
    m.base = QColor(0x3c, 0x44, 0x4e);
    m.specular = 0.3f;
    m.pickable = false;
    const int matPlatform = addMaterial(m);

    m = {};
    m.base = QColor(0xd9, 0xa4, 0x62);
    m.specular = 0.2f;
    m.pickable = false;
    const int matFigure = addMaterial(m);

    m = {};
    m.base = QColor(0x70, 0x78, 0x82);
    m.specular = 0.5f;
    m.cutaway = true;
    m.part = part(ReactorPart::ReactorCore);
    const int matSupport = addMaterial(m);

    m = {};
    m.base = QColor(0x9a, 0x9e, 0xa6);
    m.specular = 0.08f;
    m.cutaway = true;
    m.cutTop = 1.0e9f;
    m.part = part(ReactorPart::ReactorBuilding);
    const int matConcrete = addMaterial(m);

    m = {};
    m.base = QColor(0x6e, 0x72, 0x7a);
    m.specular = 0.08f;
    m.part = part(ReactorPart::ReactorBuilding);
    const int matSlab = addMaterial(m);

    m = {};
    m.base = QColor(0x2f, 0x7f, 0xc8);
    m.alpha = 0.20f;
    m.emissive = QColor(0x20, 0x70, 0xc0);
    m.emissiveBase = 0.15f;
    m.cutaway = true;
    m.cutTop = 1.0e9f;
    m.part = part(ReactorPart::ReactorPool);
    const int matPoolWall = addMaterial(m);

    m = {};
    m.base = QColor(0x7f, 0xc0, 0xf0);
    m.alpha = 0.34f;
    m.specular = 0.7f;
    m.cutaway = true;
    m.cutTop = 1.0e9f;
    m.part = part(ReactorPart::ReactorPool);
    const int matPoolSurface = addMaterial(m);

    m = {};
    m.base = QColor(0x2f, 0x7f, 0xc8);
    m.alpha = 0.13f;
    m.emissive = QColor(0x20, 0x70, 0xc0);
    m.emissiveBase = 0.12f;
    m.pickable = false;
    m.cutaway = true;
    m.cutTop = 1.0e9f;
    m.part = part(ReactorPart::None);
    poolCapMaterial_ = addMaterial(m);

    m = {};
    m.base = QColor(0x3a, 0x3e, 0x46);
    m.specular = 0.3f;
    m.part = part(ReactorPart::ContainmentVessel);
    const int matPedestal = addMaterial(m);

    {
        Builder b{newMesh(matContainment, false)};
        b.revolve({{1.46f, 0.55f}, {1.46f, 4.3f}, {1.86f, 5.1f}, {1.86f, cutawayTop()}}, 64);
    }
    {
        Builder b{newMesh(matDark, false)};
        b.revolve({{0.0f, -1.3f}, {0.9f, -1.25f}, {1.35f, -0.95f}, {1.50f, -0.5f}, {1.50f, 0.6f}}, 64);
        b.ring(1.50f, 1.46f, 0.6f, true, 64);
    }
    {
        Builder b{newMesh(matDark, false)};
        std::vector<std::pair<float, float>> prof;
        const float z0 = cutawayTop();
        for (int j = 0; j <= 14; ++j) {
            const float t = 0.5f * kPi * static_cast<float>(j) / 14;
            prof.push_back({1.86f * std::cos(t), z0 + 3.4f * std::sin(t)});
        }
        b.revolve(prof, 64);
        b.revolve({{1.90f, z0 - 0.35f}, {1.90f, z0}}, 64);
    }
    {
        Builder b{newMesh(matRpv, true)};
        std::vector<std::pair<float, float>> prof;
        for (int j = 0; j <= 8; ++j) {
            const float t = 0.5f * kPi * static_cast<float>(j) / 8;
            prof.push_back({1.18f * std::sin(t), 1.35f - 0.65f * std::cos(t)});
        }
        prof.push_back({1.18f, 17.8f});
        b.revolve(prof, 56);
        b.revolve({{1.18f, 17.8f}, {1.14f, 18.3f}, {0.95f, 18.9f}, {0.55f, 19.2f}, {0.0f, 19.3f}}, 56);
    }
    {
        Builder b{newMesh(matWaterWall, true)};
        std::vector<std::pair<float, float>> prof;
        for (int j = 0; j <= 8; ++j) {
            const float t = 0.5f * kPi * static_cast<float>(j) / 8;
            prof.push_back({rpvInnerRadius() * std::sin(t), 1.35f - 0.58f * std::cos(t)});
        }
        prof.push_back({rpvInnerRadius(), waterTop()});
        b.revolve(prof, 56);
    }
    {
        Builder b{newMesh(matSteamSpace, true)};
        b.revolve({{rpvInnerRadius() - 0.01f, waterTop()}, {rpvInnerRadius() - 0.01f, 17.8f}, {1.02f, 18.3f}, {0.8f, 18.7f}, {0.45f, 18.95f}, {0.0f, 19.0f}}, 56);
    }
    {
        Builder b{newMesh(matRiser, true)};
        b.cylinder(0, 0, 0.50f, 4.5f, 16.2f, 36);
        b.revolve({{0.72f, 4.35f}, {0.50f, 4.9f}}, 36);
    }
    {
        Builder b{newMesh(matReflector, false)};
        b.cylinder(0, 0, 0.96f, 2.15f, 4.55f, 48);
        b.cylinder(0, 0, 0.72f, 2.15f, 4.55f, 48);
        b.ring(0.72f, 0.96f, 4.55f, true, 48);
        b.ring(0.72f, 0.96f, 2.15f, false, 48);
    }
    {
        Builder b{newMesh(matCoreGlow, true)};
        b.cylinder(0, 0, 0.70f, coreBottom() - 0.1f, coreTop() + 0.15f, 40);
        b.disc(0, 0, 0.70f, coreTop() + 0.15f, true, 40);
        b.disc(0, 0, 0.70f, coreBottom() - 0.1f, false, 40);
    }
    {
        Builder b{newMesh(matSupport, false)};
        b.cylinder(0, 0, 1.12f, 1.95f, 2.15f, 48, 0, 2.0f * kPi, true, true);
        b.cylinder(0, 0, 0.72f, 2.15f, 2.28f, 32, 0, 2.0f * kPi, false, true);
    }
    const float pitch = 0.15f, half = 0.062f;
    {
        Builder rods{newMesh(matFuelRod, false)};
        Builder frames{newMesh(matFuelFrame, false)};
        for (int i = -2; i <= 2; ++i)
            for (int j = -2; j <= 2; ++j) {
                if (std::abs(i) == 2 && std::abs(j) == 2) continue;
                const float cx = i * pitch, cy = j * pitch;
                for (int a = -1; a <= 1; ++a)
                    for (int c = -1; c <= 1; ++c)
                        rods.cylinder(cx + a * 0.038f, cy + c * 0.038f, 0.0165f, coreBottom(), coreTop(), 8);
                frames.box({cx - half, cy - half, coreBottom() - 0.08f}, {cx + half, cy + half, coreBottom()});
                frames.box({cx - half, cy - half, coreTop()}, {cx + half, cy + half, coreTop() + 0.08f});
                for (int sx : {-1, 1})
                    for (int sy : {-1, 1})
                        frames.box({cx + sx * half - 0.006f, cy + sy * half - 0.006f, coreBottom()}, {cx + sx * half + 0.006f, cy + sy * half + 0.006f, coreTop()});
                for (float zz : {coreBottom() + 0.55f, coreBottom() + 1.1f, coreBottom() + 1.65f})
                    frames.box({cx - half, cy - half, zz}, {cx + half, cy + half, zz + 0.02f});
            }
    }
    {
        Builder tips{newMesh(matRodTip, false)};
        const size_t tipIndex = opaque_.size() - 1;
        Builder body{newMesh(matRod, false)};
        const size_t bodyIndex = opaque_.size() - 1;
        const int positions[9][2] = {{0, 0}, {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}, {-1, 1}, {1, -1}};
        const float zBottom = coreBottom() + 0.04f;
        for (const auto& p : positions) {
            const float cx = p[0] * pitch, cy = p[1] * pitch;
            tips.cylinder(cx, cy, 0.022f, zBottom, zBottom + 0.5f, 10, 0, 2.0f * kPi, true, false);
            body.cylinder(cx, cy, 0.022f, zBottom + 0.5f, zBottom + 2.0f, 10);
            body.cylinder(cx, cy, 0.008f, zBottom + 2.0f, zBottom + 2.35f, 6);
        }
        body.cylinder(0, 0, 0.30f, zBottom + 2.35f, zBottom + 2.42f, 28, 0, 2.0f * kPi, true, true);
        body.cylinder(0, 0, 0.05f, zBottom + 2.42f, zBottom + 11.2f, 12, 0, 2.0f * kPi, false, true);
        for (int k = 0; k < 4; ++k) {
            const float a = kPi * 0.5f * k + kPi * 0.25f;
            body.cylinder(0.14f * std::cos(a), 0.14f * std::sin(a), 0.012f, zBottom + 2.42f, zBottom + 11.2f, 6);
        }
        rodMesh_ = static_cast<int>(bodyIndex);
        rodTipMesh_ = static_cast<int>(tipIndex);
    }
    {
        Builder hdr{newMesh(matHeader, false)};
        Builder shroud{newMesh(matShroud, true)};
        Builder tubes{newMesh(matTube, false)};
        const float zLow = 5.9f, zHigh = 12.5f;
        for (int side : {-1, 1}) {
            const float a0 = side > 0 ? -0.62f : kPi - 0.62f;
            const float a1 = side > 0 ? 0.62f : kPi + 0.62f;
            shroud.cylinder(0, 0, 0.98f, zLow - 0.1f, zHigh + 0.1f, 20, a0, a1);
            shroud.cylinder(0, 0, 0.58f, zLow - 0.1f, zHigh + 0.1f, 20, a0, a1);
            for (int ring = 0; ring < 4; ++ring) {
                const float r = 0.64f + 0.1f * ring;
                const int count = 6 + ring * 2;
                for (int k = 0; k < count; ++k) {
                    const float t = -0.5f + static_cast<float>(k) / (count - 1);
                    const float a = (side > 0 ? 0.0f : kPi) + t * 1.0f;
                    tubes.cylinder(r * std::cos(a), r * std::sin(a), 0.026f, zLow, zHigh, 6);
                }
            }
            for (float zh : {zLow, zHigh}) {
                const float ang = side > 0 ? 0.0f : kPi;
                const float cx = std::cos(ang), cy = std::sin(ang);
                const int seg = 20;
                const uint32_t first = static_cast<uint32_t>(hdr.mesh.vertices.size());
                const float r0 = 0.74f, r1 = 1.3f, rr = 0.15f;
                for (int i = 0; i <= seg; ++i) {
                    const float a = 2.0f * kPi * static_cast<float>(i) / seg;
                    const float py = std::cos(a), pz = std::sin(a);
                    const V3 side_axis(-cy, cx, 0.0f);
                    const V3 n = side_axis * py + V3(0, 0, 1) * pz;
                    hdr.add(V3(cx * r0, cy * r0, zh) + n * rr, n);
                    hdr.add(V3(cx * r1, cy * r1, zh) + n * rr, n);
                }
                for (int i = 0; i < seg; ++i) {
                    const uint32_t bb = first + static_cast<uint32_t>(2 * i);
                    hdr.quad(bb, bb + 2, bb + 3, bb + 1);
                }
                const uint32_t flangeFirst = static_cast<uint32_t>(hdr.mesh.vertices.size());
                const V3 axis(cx, cy, 0.0f);
                const V3 sideAxis(-cy, cx, 0.0f);
                const float fr = 0.26f;
                const V3 cen = V3(cx * 1.18f, cy * 1.18f, zh);
                const V3 cen2 = V3(cx * 1.26f, cy * 1.26f, zh);
                for (int i = 0; i <= seg; ++i) {
                    const float a = 2.0f * kPi * static_cast<float>(i) / seg;
                    const V3 off = sideAxis * (fr * std::cos(a)) + V3(0, 0, 1) * (fr * std::sin(a));
                    const V3 n = (sideAxis * std::cos(a) + V3(0, 0, 1) * std::sin(a));
                    hdr.add(cen + off, n);
                    hdr.add(cen2 + off, n);
                }
                for (int i = 0; i < seg; ++i) {
                    const uint32_t bb = flangeFirst + static_cast<uint32_t>(2 * i);
                    hdr.quad(bb, bb + 2, bb + 3, bb + 1);
                }
                const uint32_t capC = hdr.add(cen2, axis);
                const uint32_t capFirst = static_cast<uint32_t>(hdr.mesh.vertices.size());
                for (int i = 0; i <= seg; ++i) {
                    const float a = 2.0f * kPi * static_cast<float>(i) / seg;
                    hdr.add(cen2 + sideAxis * (fr * std::cos(a)) + V3(0, 0, 1) * (fr * std::sin(a)), axis);
                }
                for (int i = 0; i < seg; ++i) hdr.tri(capC, capFirst + i, capFirst + i + 1);
            }
        }
    }
    {
        const float rr = 1.56f;
        Builder feedBody{newMesh(matFeed, false)};
        Builder steamBody{newMesh(matSteam, false)};
        Builder feedTop{newMesh(matFeedTop, false)};
        Builder steamTop{newMesh(matSteamTop, false)};
        struct Line { float angle; bool steam; float zHeader; };
        const Line lines[] = {{kPi - 0.95f, false, 5.9f}, {0.95f, false, 5.9f}, {kPi - 0.38f, true, 12.5f}, {0.38f, true, 12.5f}};
        for (const Line& L : lines) {
            const float ca = std::cos(L.angle), sa = std::sin(L.angle);
            const float hx = (L.angle > kPi * 0.5f && L.angle < kPi * 1.5f) ? -1.0f : 1.0f;
            const V3 headerEnd(hx * 1.3f, 0.0f, L.zHeader);
            const V3 radial(ca * rr, sa * rr, L.zHeader);
            const V3 pass(ca * rr, sa * rr, 21.0f);
            const float outerX = ca * 3.6f;
            const float outerY = sa * 1.2f;
            const V3 top(ca * rr, sa * rr, 27.6f);
            const V3 out(outerX, outerY, 28.7f);
            const std::vector<V3> lower = roundedPath({headerEnd, radial, pass}, 0.35f, 6);
            const std::vector<V3> upper = roundedPath({pass, top, V3(ca * (rr + 0.5f), sa * (rr + 0.5f), 28.7f), out}, 0.45f, 6);
            if (L.steam) {
                steamBody.sweep(lower, 0.085f, 10);
                steamTop.sweep(upper, 0.085f, 10);
            } else {
                feedBody.sweep(lower, 0.085f, 10);
                feedTop.sweep(upper, 0.085f, 10);
            }
        }
    }
    {
        Builder baffle{newMesh(matBaffle, false)};
        baffle.cylinder(0, 0, rpvInnerRadius() - 0.02f, 15.35f, 15.45f, 40, 0, 2.0f * kPi, true, true);
        Builder heaters{newMesh(matHeater, false)};
        for (int k = 0; k < 14; ++k) {
            const float a = 2.0f * kPi * static_cast<float>(k) / 14;
            heaters.cylinder(0.84f * std::cos(a), 0.84f * std::sin(a), 0.028f, 15.45f, 16.45f, 8, 0, 2.0f * kPi, false, true);
        }
        Builder hubs{newMesh(matBaffle, false)};
        hubs.cylinder(0, 0, 0.56f, 16.2f, 16.3f, 32, 0, 2.0f * kPi, true, true);
    }
    {
        Builder b{newMesh(matConcrete, false)};
        b.cylinder(0, 0, 6.0f, poolBottom(), 26.5f, 72);
        b.cylinder(0, 0, 5.3f, poolBottom(), 26.5f, 72);
        b.ring(5.3f, 6.0f, 26.5f, true, 72);
    }
    {
        Builder b{newMesh(matSlab, false)};
        b.cylinder(0, 0, 6.6f, -3.5f, poolBottom(), 72, 0, 2.0f * kPi, true, true);
    }
    {
        Builder b{newMesh(matPedestal, false)};
        b.cylinder(0, 0, 1.2f, poolBottom(), -1.25f, 32, 0, 2.0f * kPi, false, true);
        for (int k = 0; k < 4; ++k) {
            const float a = 0.5f * kPi * static_cast<float>(k) + 0.785f;
            b.box({1.0f * std::cos(a) - 0.12f, 1.0f * std::sin(a) - 0.12f, poolBottom()}, {1.0f * std::cos(a) + 0.12f, 1.0f * std::sin(a) + 0.12f, -1.0f});
        }
    }
    {
        Builder b{newMesh(matPoolWall, true)};
        b.cylinder(0, 0, poolRadius(), poolBottom(), poolTop(), 72);
    }
    {
        Builder b{newMesh(matPoolSurface, true)};
        b.disc(0, 0, poolRadius(), poolTop(), true, 72);
    }
    {
        Builder pf{newMesh(matPlatform, false)};
        const float z = 26.6f;
        const float hx = 5.6f, hy = 2.2f;
        pf.box({-hx, -hy, z}, {hx, hy, z + 0.12f});
        for (int i = -7; i <= 7; ++i) {
            const float t = i * 0.8f;
            pf.box({t - 0.03f, -hy, z + 0.12f}, {t + 0.03f, -hy + 0.03f, z + 1.1f});
            pf.box({t - 0.03f, hy - 0.03f, z + 0.12f}, {t + 0.03f, hy, z + 1.1f});
        }
        pf.box({-hx, -hy, z + 1.05f}, {hx, -hy + 0.04f, z + 1.1f});
        pf.box({-hx, hy - 0.04f, z + 1.05f}, {hx, hy, z + 1.1f});
        pf.box({-hx, -hy, z + 1.05f}, {-hx + 0.04f, hy, z + 1.1f});
        pf.box({hx - 0.04f, -hy, z + 1.05f}, {hx, hy, z + 1.1f});
        Builder fig{newMesh(matFigure, false)};
        const V3 base(-2.6f, -1.0f, z + 0.12f);
        fig.cylinder(base.x() - 0.08f, base.y(), 0.06f, base.z(), base.z() + 0.85f, 8, 0, 2.0f * kPi, false, true);
        fig.cylinder(base.x() + 0.08f, base.y(), 0.06f, base.z(), base.z() + 0.85f, 8, 0, 2.0f * kPi, false, true);
        fig.cylinder(base.x(), base.y(), 0.17f, base.z() + 0.85f, base.z() + 1.45f, 10, 0, 2.0f * kPi, false, true);
        fig.sphere({base.x(), base.y(), base.z() + 1.62f}, 0.11f, 10, 8);
        fig.box({base.x() - 0.27f, base.y() - 0.05f, base.z() + 1.0f}, {base.x() - 0.17f, base.y() + 0.05f, base.z() + 1.42f});
        fig.box({base.x() + 0.17f, base.y() - 0.05f, base.z() + 1.0f}, {base.x() + 0.27f, base.y() + 0.05f, base.z() + 1.42f});
    }
    setRodInsertion(rodInsertion_);
}

}
