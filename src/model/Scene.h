#pragma once

#include <memory>
#include <vector>

#include "geometry/Region.h"
#include "model/Project.h"

namespace keff {

struct LeafInstance {
    const Body* body = nullptr;
    const Body* owner = nullptr;
    Affine world;
};

namespace scene {

std::shared_ptr<const Mesh> meshFor(PrimitiveKind kind, const ParamArray& params);
std::shared_ptr<const Mesh> meshFor(const Body& body);
double heightOf(const Body& body);
Aabb localBoundsOf(const Body& body);
Vec3 pivotOf(const Body& body);
Affine localAffine(const Body& body);
Affine motionAffine(const Body& body, double time);
Affine motionAffine(const QVector<Motion>& motions, double time);
void collectLeaves(const Body& body, const Affine& parent, std::vector<LeafInstance>& out, const Body* owner = nullptr);
Aabb worldBounds(const Body& body, const Affine& parent);
bool compileRegion(const Body& body, const Affine& parent, Region* out);
Vec3 basePosition(const Aabb& bounds);
Aabb selectionBounds(const Project& project, const std::set<int>& ids);
void translate(Body& body, const Vec3& delta);
void mirrorAbout(Body& body, int axis, double planeCoordinate, const Affine& parent);
void bakeIntoChild(Body& child, const Body& group);

}

}
