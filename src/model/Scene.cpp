#include "model/Scene.h"

#include <QByteArray>
#include <QHash>
#include <cstring>
#include <QMutex>
#include <QMutexLocker>

namespace keff {

namespace scene {

std::shared_ptr<const Mesh> meshFor(PrimitiveKind kind, const ParamArray& params) {
    static QHash<QByteArray, std::shared_ptr<const Mesh>> cache;
    static QMutex mutex;
    QByteArray key(int(sizeof(int) + 4 * sizeof(double)), Qt::Uninitialized);
    const int k = static_cast<int>(kind);
    std::memcpy(key.data(), &k, sizeof(int));
    for (int i = 0; i < 4; ++i) std::memcpy(key.data() + sizeof(int) + i * sizeof(double), &params[std::size_t(i)], sizeof(double));
    QMutexLocker lock(&mutex);
    auto it = cache.find(key);
    if (it != cache.end()) return it.value();
    if (cache.size() > 512) cache.clear();
    auto mesh = std::make_shared<const Mesh>(primitives::localMesh(kind, params));
    cache.insert(key, mesh);
    return mesh;
}

std::shared_ptr<const Mesh> meshFor(const Body& body) {
    if (body.primitive != PrimitiveKind::Mesh) return meshFor(body.primitive, body.params);
    static const std::shared_ptr<const Mesh> none = std::make_shared<const Mesh>();
    return body.geometry ? body.geometry->renderMesh(body.params[0]) : none;
}

double heightOf(const Body& body) {
    if (body.primitive != PrimitiveKind::Mesh) return primitives::localHeight(body.primitive, body.params);
    return body.geometry ? body.geometry->bounds().hi.z * body.params[0] : 0.0;
}

Aabb localBoundsOf(const Body& body) {
    if (body.primitive != PrimitiveKind::Mesh) return primitives::localBounds(body.primitive, body.params);
    Aabb box;
    if (body.geometry) {
        box.expand(body.geometry->bounds().lo * body.params[0]);
        box.expand(body.geometry->bounds().hi * body.params[0]);
    }
    return box;
}

Vec3 pivotOf(const Body& body) {
    switch (body.kind) {
    case BodyKind::Primitive:
        return {0.0, 0.0, heightOf(body) / 2.0};
    case BodyKind::Group:
        return body.pivot;
    default:
        return {};
    }
}

Affine localAffine(const Body& body) {
    const Mat3 linear = Mat3::fromEulerDegrees(body.transform.euler) *
                        Mat3::diagonal(body.transform.mirror.x, body.transform.mirror.y, body.transform.mirror.z);
    const Vec3 c = pivotOf(body);
    return {linear, c + body.transform.position - linear * c};
}

Affine motionAffine(const Body& body, double time) { return motionAffine(body.motions, time); }

Affine motionAffine(const QVector<Motion>& motions, double time) {
    Affine total;
    for (const Motion& m : motions) {
        const double span = m.endTime - m.startTime;
        const double s = span <= 0.0 ? (time >= m.endTime ? 1.0 : 0.0) : std::clamp((time - m.startTime) / span, 0.0, 1.0);
        Affine step;
        if (m.kind == MotionKind::Translate) {
            step = Affine::translationOnly(m.delta * s);
        } else {
            const Mat3 r = Mat3::rotationAxisAngle(m.axis, radians(m.angle) * s);
            step = {r, m.pivot - r * m.pivot};
        }
        total = step * total;
    }
    return total;
}

void collectLeaves(const Body& body, const Affine& parent, std::vector<LeafInstance>& out, const Body* owner) {
    const Affine world = parent * localAffine(body);
    if (body.kind == BodyKind::Group) {
        const Body* groupOwner = owner ? owner : &body;
        for (const Body& c : body.children) collectLeaves(c, world, out, groupOwner);
    } else {
        out.push_back({&body, owner ? owner : &body, world});
    }
}

Aabb worldBounds(const Body& body, const Affine& parent) {
    Aabb box;
    std::vector<LeafInstance> leaves;
    collectLeaves(body, parent, leaves);
    for (const LeafInstance& leaf : leaves) {
        if (leaf.body->kind == BodyKind::Primitive) {
            const auto mesh = meshFor(*leaf.body);
            for (std::size_t i = 0; i < mesh->vertexCount(); ++i) box.expand(leaf.world.apply(mesh->position(i)));
        } else if (leaf.body->kind == BodyKind::BeamSource) {
            const Vec3 o = leaf.world.apply({});
            box.expand(o);
            box.expand(o + leaf.world.applyDirection(leaf.body->source.direction.normalized()) * 5.0);
        } else {
            const Vec3 o = leaf.world.apply({});
            box.expand(o - Vec3{0.25, 0.25, 0.25});
            box.expand(o + Vec3{0.25, 0.25, 0.25});
        }
    }
    return box;
}

bool compileRegion(const Body& body, const Affine& parent, Region* out) {
    const Affine world = parent * localAffine(body);
    if (body.kind == BodyKind::Primitive && body.primitive == PrimitiveKind::Mesh) {
        if (!body.geometry || !body.geometry->closed()) return false;
        *out = Region::meshSolid(MeshSurface::cached(body.geometry, body.params[0], world));
        return true;
    }
    if (body.kind == BodyKind::Primitive) {
        *out = primitives::localRegion(body.primitive, body.params).transformed(world);
        return true;
    }
    if (body.kind != BodyKind::Group) return false;
    std::vector<Region> solids, holes;
    for (const Body& c : body.children) {
        Region r;
        if (!compileRegion(c, world, &r)) continue;
        (c.isHoleLike() ? holes : solids).push_back(std::move(r));
    }
    if (solids.empty() && holes.empty()) return false;
    if (solids.empty()) {
        *out = holes.size() == 1 ? holes.front() : Region::unite(std::move(holes));
        return true;
    }
    Region base = solids.size() == 1 ? solids.front() : Region::unite(std::move(solids));
    if (holes.empty()) {
        *out = std::move(base);
    } else {
        Region cut = holes.size() == 1 ? holes.front() : Region::unite(std::move(holes));
        *out = Region::subtract(std::move(base), std::move(cut));
    }
    return true;
}

Vec3 basePosition(const Aabb& b) {
    const Vec3 c = b.center();
    return {c.x, c.y, b.lo.z};
}

Aabb selectionBounds(const Project& project, const std::set<int>& ids) {
    Aabb box;
    for (const Body& b : project.bodies)
        if (ids.count(b.id)) box.merge(worldBounds(b, Affine{}));
    return box;
}

void translate(Body& body, const Vec3& delta) { body.transform.position += delta; }

void mirrorAbout(Body& body, int axis, double plane, const Affine& parent) {
    const Affine world = parent * localAffine(body);
    const Vec3 center = world.apply(pivotOf(body));
    Vec3 mirrored = center;
    mirrored[axis] = 2.0 * plane - center[axis];
    Mat3 reflect = Mat3::identity();
    reflect.m[axis][axis] = -1.0;
    const Mat3 rotation = Mat3::fromEulerDegrees(body.transform.euler);
    body.transform.euler = (reflect * rotation * reflect).toEulerDegrees();
    body.transform.mirror[axis] *= -1.0;
    body.transform.position += mirrored - center;
}

void bakeIntoChild(Body& child, const Body& group) {
    const Affine groupAffine = localAffine(group);
    const Affine childAffine = localAffine(child);
    const Affine total = groupAffine * childAffine;
    const double det = total.linear.determinant();
    const Mat3 signs = Mat3::diagonal(det < 0.0 ? -1.0 : 1.0, 1.0, 1.0);
    const Mat3 rotation = total.linear * signs;
    child.transform.euler = rotation.toEulerDegrees();
    child.transform.mirror = {det < 0.0 ? -1.0 : 1.0, 1.0, 1.0};
    const Vec3 c = pivotOf(child);
    child.transform.position = total.translation + total.linear * c - c;
}

}

}
