#include <cstdio>
#include <random>

#include "geometry/Primitives.h"

using namespace keff;

namespace {

int crossings(const Mesh& mesh, const Vec3& origin, const Vec3& dir) {
    int count = 0;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vec3 a = mesh.position(mesh.indices[i]);
        const Vec3 b = mesh.position(mesh.indices[i + 1]);
        const Vec3 c = mesh.position(mesh.indices[i + 2]);
        const Vec3 e1 = b - a, e2 = c - a;
        const Vec3 pv = dir.cross(e2);
        const double det = e1.dot(pv);
        if (std::abs(det) < 1e-14) continue;
        const Vec3 tv = origin - a;
        const double u = tv.dot(pv) / det;
        if (u < 0.0 || u > 1.0) continue;
        const Vec3 qv = tv.cross(e1);
        const double v = dir.dot(qv) / det;
        if (v < 0.0 || u + v > 1.0) continue;
        if (e2.dot(qv) / det > 0.0) ++count;
    }
    return count;
}

}

int main() {
    std::mt19937_64 rng(7);
    std::uniform_real_distribution<double> uni(0.0, 1.0);
    int failures = 0;
    for (int k = 0; k < kPrimitiveKindCount; ++k) {
        const PrimitiveKind kind = static_cast<PrimitiveKind>(k);
        ParamArray params = primitives::defaultParams(kind);
        if (kind == PrimitiveKind::Cone) params[1] = 2.0;
        const Region region = primitives::localRegion(kind, params);
        const Mesh mesh = primitives::localMesh(kind, params);
        const Aabb box = primitives::localBounds(kind, params);
        Aabb meshBox;
        for (std::size_t i = 0; i < mesh.vertexCount(); ++i) meshBox.expand(mesh.position(i));
        int mismatches = 0, inside = 0;
        const int samples = 4000;
        for (int s = 0; s < samples; ++s) {
            Vec3 p;
            for (int i = 0; i < 3; ++i) p[i] = box.lo[i] + (box.hi[i] - box.lo[i]) * (uni(rng) * 1.2 - 0.1);
            const Vec3 dir = Vec3{uni(rng) - 0.5, uni(rng) - 0.5, uni(rng) - 0.5}.normalized();
            const bool byMesh = crossings(mesh, p, dir) % 2 == 1;
            const bool byRegion = region.contains(p);
            inside += byRegion;
            if (byMesh != byRegion) ++mismatches;
        }
        double boundsErr = 0.0;
        for (int i = 0; i < 3; ++i)
            boundsErr = std::max({boundsErr, std::abs(meshBox.lo[i] - box.lo[i]), std::abs(meshBox.hi[i] - box.hi[i])});
        const bool ok = mismatches <= samples / 200 && boundsErr < 1e-3 && inside > 0;
        std::printf("%-18s inside=%4d mismatches=%3d boundsErr=%.2e %s\n", primitives::kindName(kind).toUtf8().constData(),
                    inside, mismatches, boundsErr, ok ? "OK" : "FAIL");
        failures += ok ? 0 : 1;
    }

    const Region cyl = primitives::localRegion(PrimitiveKind::Cylinder, {2.0, 10.0, 0, 0});
    const double d = cyl.distanceToBoundary({0, 0, 5}, {1, 0, 0});
    std::printf("cylinder distance from axis along +x: %.6f (expect 2)\n", d);
    failures += std::abs(d - 2.0) > 1e-12;
    const double dz = cyl.distanceToBoundary({0, 0, 5}, {0, 0, 1});
    std::printf("cylinder distance along +z: %.6f (expect 5)\n", dz);
    failures += std::abs(dz - 5.0) > 1e-12;
    const Region cone = primitives::localRegion(PrimitiveKind::Cone, {5.0, 0.0, 10.0, 0});
    const double dc = cone.distanceToBoundary({0, 0, 5}, {1, 0, 0});
    std::printf("cone distance at mid-height: %.6f (expect 2.5)\n", dc);
    failures += std::abs(dc - 2.5) > 1e-12;
    const Region moved = cyl.transformed(Affine{Mat3::rotationY(kPi / 2), {100, 0, 0}});
    std::printf("rotated cylinder contains (101,0,0): %d (expect 1), (100,0,5): %d (expect 0)\n",
                moved.contains({101, 0, 0}), moved.contains({100, 0, 5}));
    failures += !moved.contains({101, 0, 0}) || moved.contains({100, 0, 5});
    std::printf(failures ? "FAILED\n" : "ALL PASSED\n");
    return failures;
}
