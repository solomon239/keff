#include "app/Outline.h"

#include <unordered_map>
#include <array>
#include <cmath>
#include <tuple>

#include "model/Scene.h"

namespace keff::outline {

namespace {

using Key = std::tuple<long long, long long, long long>;

Key quantise(const Vec3& p) {
    constexpr double scale = 1.0e6;
    return {std::llround(p.x * scale), std::llround(p.y * scale), std::llround(p.z * scale)};
}

struct EdgeKey {
    Key a;
    Key b;
    bool operator==(const EdgeKey& o) const { return a == o.a && b == o.b; }
};

std::size_t hashKey(const Key& k) {
    std::size_t h = std::hash<long long>()(std::get<0>(k));
    h = h * 1000003u ^ std::hash<long long>()(std::get<1>(k));
    h = h * 1000003u ^ std::hash<long long>()(std::get<2>(k));
    return h;
}

struct EdgeHash {
    std::size_t operator()(const EdgeKey& e) const { return hashKey(e.a) * 31u ^ hashKey(e.b); }
};

struct EdgeRecord {
    Vec3 a;
    Vec3 b;
    std::vector<Vec3> normals;
};

void leavesOf(const Project& project, double time, std::vector<LeafInstance>& leaves) {
    for (const Body& top : project.bodies) {
        if (!top.visible || !top.isSolidCapable()) continue;
        const Affine pose = scene::motionAffine(top, time);
        std::vector<LeafInstance> found;
        scene::collectLeaves(top, pose, found);
        for (const LeafInstance& leaf : found) {
            if (leaf.body->kind != BodyKind::Primitive || leaf.body->isHoleLike()) continue;
            leaves.push_back(leaf);
        }
    }
}

}

std::vector<Segment> featureEdges(const Project& project, double time, double creaseDegrees) {
    std::vector<LeafInstance> leaves;
    leavesOf(project, time, leaves);
    const double cosLimit = std::cos(radians(creaseDegrees));
    std::vector<Segment> out;
    for (const LeafInstance& leaf : leaves) {
        const auto mesh = scene::meshFor(leaf.body->primitive, leaf.body->params);
        std::unordered_map<EdgeKey, EdgeRecord, EdgeHash> edges;
        for (std::size_t i = 0; i + 2 < mesh->indices.size(); i += 3) {
            const Vec3 p[3] = {leaf.world.apply(mesh->position(mesh->indices[i])), leaf.world.apply(mesh->position(mesh->indices[i + 1])),
                               leaf.world.apply(mesh->position(mesh->indices[i + 2]))};
            Vec3 n = (p[1] - p[0]).cross(p[2] - p[0]);
            if (n.norm2() < 1e-24) continue;
            n = n.normalized();
            for (int e = 0; e < 3; ++e) {
                const Vec3& u = p[e];
                const Vec3& v = p[(e + 1) % 3];
                Key ku = quantise(u), kv = quantise(v);
                if (ku == kv) continue;
                EdgeKey key = ku < kv ? EdgeKey{ku, kv} : EdgeKey{kv, ku};
                auto it = edges.find(key);
                if (it == edges.end()) it = edges.emplace(key, EdgeRecord{u, v, {}}).first;
                it->second.normals.push_back(n);
            }
        }
        for (const auto& entry : edges) {
            const EdgeRecord& rec = entry.second;
            bool feature = rec.normals.size() != 2;
            if (!feature) feature = rec.normals[0].dot(rec.normals[1]) < cosLimit;
            if (feature) out.push_back({rec.a, rec.b});
        }
    }
    return out;
}

std::vector<Segment> planeSection(const Project& project, double time, int axis, double coordinate) {
    std::vector<LeafInstance> leaves;
    leavesOf(project, time, leaves);
    std::vector<Segment> out;
    for (const LeafInstance& leaf : leaves) {
        const auto mesh = scene::meshFor(leaf.body->primitive, leaf.body->params);
        for (std::size_t i = 0; i + 2 < mesh->indices.size(); i += 3) {
            const Vec3 p[3] = {leaf.world.apply(mesh->position(mesh->indices[i])), leaf.world.apply(mesh->position(mesh->indices[i + 1])),
                               leaf.world.apply(mesh->position(mesh->indices[i + 2]))};
            const double d[3] = {p[0][axis] - coordinate, p[1][axis] - coordinate, p[2][axis] - coordinate};
            if ((d[0] > 0 && d[1] > 0 && d[2] > 0) || (d[0] < 0 && d[1] < 0 && d[2] < 0)) continue;
            if (d[0] == 0.0 && d[1] == 0.0 && d[2] == 0.0) continue;
            std::vector<Vec3> hits;
            for (int e = 0; e < 3; ++e) {
                const int f = (e + 1) % 3;
                if (d[e] == 0.0) {
                    hits.push_back(p[e]);
                } else if ((d[e] < 0.0) != (d[f] < 0.0) && d[f] != 0.0) {
                    const double t = d[e] / (d[e] - d[f]);
                    hits.push_back(p[e] + (p[f] - p[e]) * t);
                }
            }
            std::vector<Vec3> unique;
            for (const Vec3& h : hits) {
                bool seen = false;
                for (const Vec3& u : unique)
                    if ((h - u).norm2() < 1e-18) seen = true;
                if (!seen) unique.push_back(h);
            }
            if (unique.size() == 2) out.push_back({unique[0], unique[1]});
        }
    }
    return out;
}

std::vector<Segment> clipToHalfSpace(const std::vector<Segment>& segments, int axis, double position, bool keepUpper) {
    std::vector<Segment> out;
    const double sign = keepUpper ? 1.0 : -1.0;
    for (const Segment& s : segments) {
        const double da = sign * (s.a[axis] - position);
        const double db = sign * (s.b[axis] - position);
        if (da >= 0.0 && db >= 0.0) {
            out.push_back(s);
        } else if (da < 0.0 && db < 0.0) {
            continue;
        } else {
            const double t = da / (da - db);
            const Vec3 m = s.a + (s.b - s.a) * t;
            if (da >= 0.0) out.push_back({s.a, m});
            else out.push_back({m, s.b});
        }
    }
    return out;
}

}
