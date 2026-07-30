#pragma once

#include <vector>

#include "geometry/Surface.h"

namespace keff {

struct Region {
    enum class Op { Leaf, And, Or, Not };

    Op op = Op::Leaf;
    int sense = -1;
    int surfaceId = 0;
    Surface surface;
    std::vector<Region> children;

    static Region leaf(const Surface& surface, int sense);
    static Region halfspace(const Vec3& normal, double offset);
    static Region intersection(std::vector<Region> parts);
    static Region unite(std::vector<Region> parts);
    static Region complement(Region part);
    static Region subtract(Region base, Region cut);

    bool contains(const Vec3& r) const;
    double distanceToBoundary(const Vec3& r, const Vec3& u) const;
    Region transformed(const Affine& transform) const;
    bool containsDirectional(const Vec3& r, const Vec3& u, int crossedId) const;
    double nextBoundary(const Vec3& r, const Vec3& u, int lastId, int* hitId) const;
    static void assignSurfaceIds(Region& region, int& counter);
};

}
