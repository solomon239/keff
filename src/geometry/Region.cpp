#include "geometry/Region.h"

namespace keff {

Region Region::leaf(const Surface& surface, int sense) {
    Region r;
    r.op = Op::Leaf;
    r.surface = surface;
    r.sense = sense;
    return r;
}

Region Region::meshSolid(std::shared_ptr<const MeshSurface> surface) {
    Region r;
    r.op = Op::Mesh;
    r.mesh = std::move(surface);
    return r;
}

Region Region::halfspace(const Vec3& normal, double offset) {
    return leaf(Surface::plane(normal, offset), -1);
}

Region Region::intersection(std::vector<Region> parts) {
    Region r;
    r.op = Op::And;
    r.children = std::move(parts);
    return r;
}

Region Region::unite(std::vector<Region> parts) {
    Region r;
    r.op = Op::Or;
    r.children = std::move(parts);
    return r;
}

Region Region::complement(Region part) {
    Region r;
    r.op = Op::Not;
    r.children.push_back(std::move(part));
    return r;
}

Region Region::subtract(Region base, Region cut) {
    std::vector<Region> parts;
    parts.push_back(std::move(base));
    parts.push_back(complement(std::move(cut)));
    return intersection(std::move(parts));
}

bool Region::contains(const Vec3& r) const {
    switch (op) {
    case Op::Leaf: {
        const double f = surface.evaluate(r);
        return sense < 0 ? f < 0.0 : f >= 0.0;
    }
    case Op::And:
        for (const Region& c : children)
            if (!c.contains(r)) return false;
        return true;
    case Op::Or:
        for (const Region& c : children)
            if (c.contains(r)) return true;
        return false;
    case Op::Not:
        return !children.front().contains(r);
    case Op::Mesh:
        return mesh->contains(r);
    }
    return false;
}

double Region::distanceToBoundary(const Vec3& r, const Vec3& u) const {
    if (op == Op::Leaf) return surface.distance(r, u, false);
    if (op == Op::Mesh) return mesh->distance(r, u);
    double best = kInf;
    for (const Region& c : children) best = std::min(best, c.distanceToBoundary(r, u));
    return best;
}

Region Region::transformed(const Affine& transform) const {
    Region out = *this;
    if (op == Op::Leaf) {
        out.surface = surface.transformed(transform);
    } else {
        for (Region& c : out.children) c = c.transformed(transform);
    }
    return out;
}

bool Region::containsDirectional(const Vec3& r, const Vec3& u, int crossedId) const {
    switch (op) {
    case Op::Leaf: {
        const double f = surface.evaluate(r);
        const double tolerance = 1e-12 * (1.0 + r.norm2() + surface.origin.norm2() + surface.coefficient * surface.coefficient);
        bool positive;
        if (surfaceId == crossedId || std::abs(f) < tolerance) positive = surface.normal(r).dot(u) >= 0.0;
        else positive = f >= 0.0;
        return sense < 0 ? !positive : positive;
    }
    case Op::And:
        for (const Region& c : children)
            if (!c.containsDirectional(r, u, crossedId)) return false;
        return true;
    case Op::Or:
        for (const Region& c : children)
            if (c.containsDirectional(r, u, crossedId)) return true;
        return false;
    case Op::Not:
        return !children.front().containsDirectional(r, u, crossedId);
    case Op::Mesh:
        return mesh->containsDirectional(r, u);
    }
    return false;
}

double Region::nextBoundary(const Vec3& r, const Vec3& u, int lastId, int* hitId) const {
    if (op == Op::Leaf) {
        const double d = surface.distance(r, u, surfaceId == lastId);
        if (d < kInf && hitId) *hitId = surfaceId;
        return d;
    }
    if (op == Op::Mesh) {
        const double d = mesh->distance(r, u);
        if (d < kInf && hitId) *hitId = surfaceId;
        return d;
    }
    double best = kInf;
    for (const Region& c : children) {
        int id = 0;
        const double d = c.nextBoundary(r, u, lastId, &id);
        if (d < best) {
            best = d;
            if (hitId) *hitId = id;
        }
    }
    return best;
}

void Region::assignSurfaceIds(Region& region, int& counter) {
    if (region.op == Op::Leaf || region.op == Op::Mesh) region.surfaceId = ++counter;
    for (Region& c : region.children) assignSurfaceIds(c, counter);
}

}
