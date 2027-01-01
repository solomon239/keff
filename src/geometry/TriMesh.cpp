#include "geometry/TriMesh.h"

#include <QCryptographicHash>
#include <QDataStream>
#include <QHash>
#include <QIODevice>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <unordered_map>

#include "geometry/Primitives.h"

namespace keff {

Aabb TriMesh::bounds() const {
    Aabb box;
    for (const std::uint32_t i : indices) box.expand(vertices[i]);
    return box;
}

double TriMesh::signedVolume() const {
    if (indices.empty()) return 0.0;
    const Vec3 o = vertices[indices.front()];
    double six = 0.0;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
        six += (vertices[indices[i]] - o).dot((vertices[indices[i + 1]] - o).cross(vertices[indices[i + 2]] - o));
    return six / 6.0;
}

void TriMesh::append(const TriMesh& other) {
    const std::uint32_t offset = static_cast<std::uint32_t>(vertices.size());
    vertices.insert(vertices.end(), other.vertices.begin(), other.vertices.end());
    for (const std::uint32_t i : other.indices) indices.push_back(i + offset);
}

namespace trimesh {

namespace {

struct CellKey {
    long long x, y, z;
    bool operator==(const CellKey& o) const { return x == o.x && y == o.y && z == o.z; }
};

struct CellHash {
    std::size_t operator()(const CellKey& k) const {
        std::uint64_t h = static_cast<std::uint64_t>(k.x) * 0x9E3779B97F4A7C15ULL;
        h = (h ^ static_cast<std::uint64_t>(k.y)) * 0xC2B2AE3D27D4EB4FULL;
        h = (h ^ static_cast<std::uint64_t>(k.z)) * 0x165667B19E3779F9ULL;
        return static_cast<std::size_t>(h);
    }
};

std::uint64_t edgeKey(std::uint32_t a, std::uint32_t b) {
    if (a > b) std::swap(a, b);
    return (static_cast<std::uint64_t>(a) << 32) | b;
}

struct EdgeUse {
    int first = -1;
    int second = -1;
    int count = 0;
};

std::unordered_map<std::uint64_t, EdgeUse> edgeMap(const TriMesh& mesh) {
    std::unordered_map<std::uint64_t, EdgeUse> edges;
    edges.reserve(mesh.indices.size());
    for (std::size_t t = 0; t < mesh.triangleCount(); ++t) {
        for (int e = 0; e < 3; ++e) {
            EdgeUse& use = edges[edgeKey(mesh.indices[3 * t + e], mesh.indices[3 * t + (e + 1) % 3])];
            if (use.count == 0) use.first = static_cast<int>(t);
            else if (use.count == 1) use.second = static_cast<int>(t);
            ++use.count;
        }
    }
    return edges;
}

int direction(const TriMesh& mesh, int t, std::uint32_t a, std::uint32_t b) {
    for (int e = 0; e < 3; ++e) {
        const std::uint32_t i = mesh.indices[3 * t + e];
        const std::uint32_t j = mesh.indices[3 * t + (e + 1) % 3];
        if (i == a && j == b) return 1;
        if (i == b && j == a) return -1;
    }
    return 0;
}

std::vector<std::vector<int>> components(const TriMesh& mesh) {
    const auto edges = edgeMap(mesh);
    const int count = static_cast<int>(mesh.triangleCount());
    std::vector<int> parent(static_cast<std::size_t>(count));
    std::iota(parent.begin(), parent.end(), 0);
    auto root = [&](int i) {
        while (parent[i] != i) {
            parent[i] = parent[parent[i]];
            i = parent[i];
        }
        return i;
    };
    for (std::size_t t = 0; t < mesh.triangleCount(); ++t) {
        for (int e = 0; e < 3; ++e) {
            const EdgeUse& use = edges.at(edgeKey(mesh.indices[3 * t + e], mesh.indices[3 * t + (e + 1) % 3]));
            const int a = root(static_cast<int>(t));
            const int b = root(use.first);
            if (a != b) parent[a] = b;
        }
    }
    std::vector<std::vector<int>> out;
    std::vector<int> slot(static_cast<std::size_t>(count), -1);
    for (int t = 0; t < count; ++t) {
        const int r = root(t);
        if (slot[r] < 0) {
            slot[r] = static_cast<int>(out.size());
            out.emplace_back();
        }
        out[static_cast<std::size_t>(slot[r])].push_back(t);
    }
    return out;
}

TriMesh subset(const TriMesh& mesh, const std::vector<int>& triangles) {
    TriMesh out;
    std::unordered_map<std::uint32_t, std::uint32_t> remap;
    for (const int t : triangles) {
        for (int e = 0; e < 3; ++e) {
            const std::uint32_t old = mesh.indices[3 * t + e];
            auto it = remap.find(old);
            if (it == remap.end()) {
                it = remap.emplace(old, static_cast<std::uint32_t>(out.vertices.size())).first;
                out.vertices.push_back(mesh.vertices[old]);
            }
            out.indices.push_back(it->second);
        }
    }
    return out;
}

void flip(TriMesh& mesh) {
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
}

void makeConsistent(TriMesh& mesh) {
    const auto edges = edgeMap(mesh);
    std::vector<char> seen(mesh.triangleCount(), 0);
    std::vector<int> stack;
    for (std::size_t start = 0; start < mesh.triangleCount(); ++start) {
        if (seen[start]) continue;
        seen[start] = 1;
        stack.push_back(static_cast<int>(start));
        while (!stack.empty()) {
            const int t = stack.back();
            stack.pop_back();
            for (int e = 0; e < 3; ++e) {
                const std::uint32_t a = mesh.indices[3 * t + e];
                const std::uint32_t b = mesh.indices[3 * t + (e + 1) % 3];
                const EdgeUse& use = edges.at(edgeKey(a, b));
                if (use.count != 2) continue;
                const int other = use.first == t ? use.second : use.first;
                if (other < 0 || seen[static_cast<std::size_t>(other)]) continue;
                if (direction(mesh, other, a, b) == direction(mesh, t, a, b))
                    std::swap(mesh.indices[3 * other + 1], mesh.indices[3 * other + 2]);
                seen[static_cast<std::size_t>(other)] = 1;
                stack.push_back(other);
            }
        }
    }
}

struct Shell {
    TriMesh mesh;
    Aabb box;
    double volume = 0.0;
    int parent = -1;
    int depth = 0;
};

std::vector<Shell> nestedShells(const TriMesh& mesh) {
    std::vector<Shell> shells;
    for (const auto& part : components(mesh)) {
        Shell s;
        s.mesh = subset(mesh, part);
        makeConsistent(s.mesh);
        s.volume = s.mesh.signedVolume();
        if (s.volume < 0.0) {
            flip(s.mesh);
            s.volume = -s.volume;
        }
        s.box = s.mesh.bounds();
        shells.push_back(std::move(s));
    }
    std::stable_sort(shells.begin(), shells.end(), [](const Shell& a, const Shell& b) { return a.volume > b.volume; });
    if (shells.size() > 5000) return shells;
    std::vector<std::unique_ptr<MeshSurface>> surfaces(shells.size());
    for (std::size_t i = 1; i < shells.size(); ++i) {
        const TriMesh& m = shells[i].mesh;
        const Vec3 probe = (m.vertices[m.indices[0]] + m.vertices[m.indices[1]] + m.vertices[m.indices[2]]) / 3.0;
        for (std::size_t j = i; j-- > 0;) {
            bool boxed = true;
            for (int k = 0; k < 3; ++k)
                if (shells[i].box.lo[k] < shells[j].box.lo[k] - 1e-9 || shells[i].box.hi[k] > shells[j].box.hi[k] + 1e-9) boxed = false;
            if (!boxed) continue;
            if (!surfaces[j]) surfaces[j] = std::make_unique<MeshSurface>(shells[j].mesh, 1.0, Affine{});
            if (!surfaces[j]->contains(probe)) continue;
            shells[i].parent = static_cast<int>(j);
            shells[i].depth = shells[j].depth + 1;
            break;
        }
    }
    return shells;
}

}

void weld(TriMesh& mesh, double tolerance) {
    const double cell = std::max(tolerance, 1e-12) * 2.0;
    std::unordered_map<CellKey, std::vector<std::uint32_t>, CellHash> grid;
    std::vector<Vec3> kept;
    std::vector<std::uint32_t> remap(mesh.vertices.size());
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const Vec3& p = mesh.vertices[i];
        const CellKey key{std::llround(std::floor(p.x / cell)), std::llround(std::floor(p.y / cell)), std::llround(std::floor(p.z / cell))};
        long long found = -1;
        for (int dx = -1; dx <= 1 && found < 0; ++dx)
            for (int dy = -1; dy <= 1 && found < 0; ++dy)
                for (int dz = -1; dz <= 1 && found < 0; ++dz) {
                    const auto it = grid.find({key.x + dx, key.y + dy, key.z + dz});
                    if (it == grid.end()) continue;
                    for (const std::uint32_t j : it->second)
                        if ((kept[j] - p).norm2() <= tolerance * tolerance) {
                            found = j;
                            break;
                        }
                }
        if (found < 0) {
            found = static_cast<long long>(kept.size());
            kept.push_back(p);
            grid[key].push_back(static_cast<std::uint32_t>(found));
        }
        remap[i] = static_cast<std::uint32_t>(found);
    }
    std::vector<std::uint32_t> indices;
    indices.reserve(mesh.indices.size());
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const std::uint32_t a = remap[mesh.indices[i]];
        const std::uint32_t b = remap[mesh.indices[i + 1]];
        const std::uint32_t c = remap[mesh.indices[i + 2]];
        if (a == b || b == c || c == a) continue;
        indices.insert(indices.end(), {a, b, c});
    }
    mesh.vertices = std::move(kept);
    mesh.indices = std::move(indices);
}

bool isClosed(const TriMesh& mesh) {
    if (mesh.triangleCount() < 4) return false;
    for (const auto& entry : edgeMap(mesh))
        if (entry.second.count != 2) return false;
    return true;
}

std::vector<TriMesh> splitSolids(const TriMesh& mesh) {
    std::vector<TriMesh> out;
    if (mesh.empty()) return out;
    if (!isClosed(mesh)) {
        for (const auto& part : components(mesh)) out.push_back(subset(mesh, part));
        return out;
    }
    std::vector<Shell> shells = nestedShells(mesh);
    std::vector<int> slot(shells.size(), -1);
    for (std::size_t i = 0; i < shells.size(); ++i) {
        if (shells[i].depth % 2 == 0) {
            slot[i] = static_cast<int>(out.size());
            out.push_back(std::move(shells[i].mesh));
        } else {
            flip(shells[i].mesh);
            out[static_cast<std::size_t>(slot[static_cast<std::size_t>(shells[i].parent)])].append(shells[i].mesh);
        }
    }
    return out;
}

void orientOutward(TriMesh& mesh) {
    if (mesh.empty() || !isClosed(mesh)) return;
    std::vector<Shell> shells = nestedShells(mesh);
    TriMesh out;
    for (Shell& s : shells) {
        if (s.depth % 2 != 0) flip(s.mesh);
        out.append(s.mesh);
    }
    mesh = std::move(out);
}

TriMesh prepare(TriMesh mesh) {
    const Aabb box = mesh.bounds();
    if (!box.valid()) return {};
    weld(mesh, std::max(box.size().norm() * 1e-7, 1e-12));
    return mesh;
}

}

namespace {

constexpr quint32 kMagic = 0x4B46534D;

std::mutex& registryMutex() {
    static std::mutex m;
    return m;
}

QHash<QString, std::shared_ptr<const SolidAsset>>& registry() {
    static QHash<QString, std::shared_ptr<const SolidAsset>> r;
    return r;
}

QByteArray pack(const TriMesh& mesh) {
    QByteArray raw;
    QDataStream out(&raw, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.setFloatingPointPrecision(QDataStream::DoublePrecision);
    out << kMagic << quint32(mesh.vertices.size()) << quint32(mesh.triangleCount());
    for (const Vec3& v : mesh.vertices) out << v.x << v.y << v.z;
    for (const std::uint32_t i : mesh.indices) out << quint32(i);
    return raw;
}

}

std::shared_ptr<const SolidAsset> SolidAsset::create(TriMesh mesh) {
    if (mesh.empty()) return nullptr;
    const QByteArray raw = pack(mesh);
    const QString key = QString::fromLatin1(QCryptographicHash::hash(raw, QCryptographicHash::Sha1).toHex());
    {
        std::lock_guard<std::mutex> lock(registryMutex());
        const auto it = registry().constFind(key);
        if (it != registry().constEnd()) return it.value();
    }
    auto asset = std::make_shared<SolidAsset>();
    asset->mesh_ = std::move(mesh);
    asset->key_ = key;
    asset->encoded_ = qCompress(raw, 6).toBase64();
    asset->closed_ = trimesh::isClosed(asset->mesh_);
    asset->bounds_ = asset->mesh_.bounds();
    asset->volume_ = std::abs(asset->mesh_.signedVolume());
    std::lock_guard<std::mutex> lock(registryMutex());
    registry().insert(key, asset);
    return asset;
}

std::shared_ptr<const SolidAsset> SolidAsset::find(const QString& key) {
    std::lock_guard<std::mutex> lock(registryMutex());
    return registry().value(key);
}

std::shared_ptr<const SolidAsset> SolidAsset::decode(const QByteArray& data) {
    const QByteArray compressed = QByteArray::fromBase64(data);
    if (compressed.size() < 4) return nullptr;
    const auto* head = reinterpret_cast<const unsigned char*>(compressed.constData());
    const quint32 expected = (quint32(head[0]) << 24) | (quint32(head[1]) << 16) | (quint32(head[2]) << 8) | head[3];
    if (expected > 512u * 1024u * 1024u) return nullptr;
    const QByteArray raw = qUncompress(compressed);
    QDataStream in(raw);
    in.setByteOrder(QDataStream::LittleEndian);
    in.setFloatingPointPrecision(QDataStream::DoublePrecision);
    quint32 magic = 0, vertices = 0, triangles = 0;
    in >> magic >> vertices >> triangles;
    if (magic != kMagic || qint64(raw.size()) != 12 + qint64(vertices) * 24 + qint64(triangles) * 12) return nullptr;
    TriMesh mesh;
    mesh.vertices.resize(vertices);
    for (Vec3& v : mesh.vertices) {
        in >> v.x >> v.y >> v.z;
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) return nullptr;
    }
    mesh.indices.resize(std::size_t(triangles) * 3);
    for (std::uint32_t& i : mesh.indices) {
        quint32 value = 0;
        in >> value;
        if (value >= vertices) return nullptr;
        i = value;
    }
    return create(std::move(mesh));
}

std::shared_ptr<const Mesh> SolidAsset::renderMesh(double scale) const {
    std::lock_guard<std::mutex> lock(renderMutex_);
    if (render_ && renderScale_ == scale) return render_;
    std::vector<Vec3> face(mesh_.triangleCount());
    std::vector<std::vector<std::uint32_t>> around(mesh_.vertices.size());
    for (std::size_t t = 0; t < face.size(); ++t) {
        const Vec3& a = mesh_.vertices[mesh_.indices[3 * t]];
        face[t] = (mesh_.vertices[mesh_.indices[3 * t + 1]] - a).cross(mesh_.vertices[mesh_.indices[3 * t + 2]] - a);
        for (int e = 0; e < 3; ++e) around[mesh_.indices[3 * t + e]].push_back(static_cast<std::uint32_t>(t));
    }
    const double crease = std::cos(radians(35.0));
    auto out = std::make_shared<Mesh>();
    for (std::size_t t = 0; t < face.size(); ++t) {
        const Vec3 own = face[t].normalized();
        for (int e = 0; e < 3; ++e) {
            const std::uint32_t v = mesh_.indices[3 * t + e];
            Vec3 n;
            if (around[v].size() <= 64) {
                for (const std::uint32_t other : around[v])
                    if (face[other].normalized().dot(own) >= crease) n += face[other];
            }
            out->indices.push_back(out->addVertex(mesh_.vertices[v] * scale, n.norm2() > 0.0 ? n.normalized() : own));
        }
    }
    render_ = out;
    renderScale_ = scale;
    return render_;
}

MeshSurface::MeshSurface(const TriMesh& local, double scale, const Affine& world) {
    const bool mirrored = world.linear.determinant() < 0.0;
    std::vector<Vec3> points(local.vertices.size());
    for (std::size_t i = 0; i < points.size(); ++i) points[i] = world.apply(local.vertices[i] * scale);
    triangles_.reserve(local.triangleCount());
    double extent = 0.0;
    for (std::size_t i = 0; i + 2 < local.indices.size(); i += 3) {
        Triangle t;
        t.a = points[local.indices[i]];
        t.b = points[local.indices[i + (mirrored ? 2 : 1)]];
        t.c = points[local.indices[i + (mirrored ? 1 : 2)]];
        const Vec3 n = (t.b - t.a).cross(t.c - t.a);
        if (!(n.norm2() > 0.0)) continue;
        t.normal = n.normalized();
        for (const Vec3* p : {&t.a, &t.b, &t.c}) {
            bounds_.expand(*p);
            extent = std::max({extent, std::abs(p->x), std::abs(p->y), std::abs(p->z)});
        }
        triangles_.push_back(t);
    }
    epsilon_ = 1e-9 + 1e-12 * extent;
    if (!triangles_.empty()) build(0, static_cast<int>(triangles_.size()));
}

std::shared_ptr<const MeshSurface> MeshSurface::cached(const std::shared_ptr<const SolidAsset>& asset, double scale, const Affine& world) {
    static std::mutex mutex;
    static QHash<QByteArray, std::weak_ptr<const MeshSurface>> cache;
    QByteArray key = asset->key().toLatin1();
    key.append(reinterpret_cast<const char*>(&scale), sizeof(scale));
    for (const auto& row : world.linear.m) key.append(reinterpret_cast<const char*>(row.data()), sizeof(double) * 3);
    key.append(reinterpret_cast<const char*>(&world.translation), sizeof(Vec3));
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (auto found = cache.value(key).lock()) return found;
    }
    auto surface = std::make_shared<const MeshSurface>(asset->mesh(), scale, world);
    std::lock_guard<std::mutex> lock(mutex);
    if (cache.size() > 1024) cache.clear();
    cache.insert(key, surface);
    return surface;
}

int MeshSurface::build(int first, int count) {
    Node node;
    Aabb centres;
    for (int i = first; i < first + count; ++i) {
        const Triangle& t = triangles_[static_cast<std::size_t>(i)];
        node.box.expand(t.a);
        node.box.expand(t.b);
        node.box.expand(t.c);
        centres.expand((t.a + t.b + t.c) / 3.0);
    }
    for (int k = 0; k < 3; ++k) {
        node.box.lo[k] -= epsilon_;
        node.box.hi[k] += epsilon_;
    }
    const int index = static_cast<int>(nodes_.size());
    nodes_.push_back(node);
    if (count <= 4) {
        nodes_[static_cast<std::size_t>(index)].first = first;
        nodes_[static_cast<std::size_t>(index)].count = count;
        return index;
    }
    const Vec3 size = centres.size();
    const int axis = size.x >= size.y && size.x >= size.z ? 0 : (size.y >= size.z ? 1 : 2);
    const int half = count / 2;
    std::nth_element(triangles_.begin() + first, triangles_.begin() + first + half, triangles_.begin() + first + count,
                     [axis](const Triangle& a, const Triangle& b) { return a.a[axis] + a.b[axis] + a.c[axis] < b.a[axis] + b.b[axis] + b.c[axis]; });
    const int left = build(first, half);
    const int right = build(first + half, count - half);
    nodes_[static_cast<std::size_t>(index)].left = left;
    nodes_[static_cast<std::size_t>(index)].right = right;
    return index;
}

MeshSurface::Hit MeshSurface::nearest(const Vec3& r, const Vec3& u) const {
    Hit hit;
    if (nodes_.empty()) return hit;
    const double au[3] = {std::abs(u.x), std::abs(u.y), std::abs(u.z)};
    const int kz = au[0] > au[1] ? (au[0] > au[2] ? 0 : 2) : (au[1] > au[2] ? 1 : 2);
    int kx = (kz + 1) % 3;
    int ky = (kx + 1) % 3;
    if (u[kz] < 0.0) std::swap(kx, ky);
    const double sx = u[kx] / u[kz], sy = u[ky] / u[kz], sz = 1.0 / u[kz];

    int stack[96];
    int top = 0;
    stack[top++] = 0;
    double facing = 0.0;
    while (top > 0) {
        const Node& node = nodes_[static_cast<std::size_t>(stack[--top])];
        double t0 = 0.0, t1 = hit.t < kInf ? hit.t + epsilon_ : kInf;
        bool miss = false;
        for (int k = 0; k < 3 && !miss; ++k) {
            if (u[k] == 0.0) {
                miss = r[k] < node.box.lo[k] || r[k] > node.box.hi[k];
                continue;
            }
            double a = (node.box.lo[k] - r[k]) / u[k];
            double b = (node.box.hi[k] - r[k]) / u[k];
            if (a > b) std::swap(a, b);
            t0 = std::max(t0, a);
            t1 = std::min(t1, b * (1.0 + 1e-12));
            miss = t0 > t1;
        }
        if (miss) continue;
        if (node.count == 0) {
            stack[top++] = node.left;
            stack[top++] = node.right;
            continue;
        }
        for (int i = node.first; i < node.first + node.count; ++i) {
            const Triangle& tri = triangles_[static_cast<std::size_t>(i)];
            const Vec3 a = tri.a - r, b = tri.b - r, c = tri.c - r;
            const double ax = a[kx] - sx * a[kz], ay = a[ky] - sy * a[kz];
            const double bx = b[kx] - sx * b[kz], by = b[ky] - sy * b[kz];
            const double cx = c[kx] - sx * c[kz], cy = c[ky] - sy * c[kz];
            const double e0 = cx * by - cy * bx;
            const double e1 = ax * cy - ay * cx;
            const double e2 = bx * ay - by * ax;
            if ((e0 < 0.0 || e1 < 0.0 || e2 < 0.0) && (e0 > 0.0 || e1 > 0.0 || e2 > 0.0)) continue;
            const double det = e0 + e1 + e2;
            if (det == 0.0) continue;
            const double t = (e0 * a[kz] + e1 * b[kz] + e2 * c[kz]) * sz / det;
            if (!(t > epsilon_)) continue;
            const double cosine = tri.normal.dot(u);
            if (t < hit.t - epsilon_) {
                hit.t = t;
                hit.cosine = cosine;
                facing = cosine;
                hit.ambiguous = false;
            } else if (t <= hit.t + epsilon_) {
                if (cosine * facing <= 0.0) hit.ambiguous = true;
                if (t < hit.t) hit.t = t;
            }
        }
    }
    if (hit.t < kInf && std::abs(hit.cosine) < 1e-9) hit.ambiguous = true;
    return hit;
}

double MeshSurface::distance(const Vec3& r, const Vec3& u) const { return nearest(r, u).t; }

bool MeshSurface::containsDirectional(const Vec3& r, const Vec3& u) const {
    for (int k = 0; k < 3; ++k)
        if (r[k] < bounds_.lo[k] - epsilon_ || r[k] > bounds_.hi[k] + epsilon_) return false;
    Vec3 d = u;
    Hit hit = nearest(r, d);
    for (int attempt = 1; hit.ambiguous && attempt <= 6; ++attempt) {
        d = (u + Vec3{0.5377, -0.8622, 0.3188} * (1e-7 * std::pow(8.0, attempt))).normalized();
        hit = nearest(r, d);
    }
    return hit.t < kInf && hit.cosine > 0.0;
}

bool MeshSurface::contains(const Vec3& r) const {
    return containsDirectional(r, Vec3{0.5773502691896258, 0.5751, 0.5796}.normalized());
}

}
