#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include <QByteArray>
#include <QString>

#include "core/Math.h"

namespace keff {

struct Mesh;

struct TriMesh {
    std::vector<Vec3> vertices;
    std::vector<std::uint32_t> indices;

    bool empty() const { return indices.empty(); }
    std::size_t triangleCount() const { return indices.size() / 3; }
    Aabb bounds() const;
    double signedVolume() const;
    void append(const TriMesh& other);
};

namespace trimesh {

void weld(TriMesh& mesh, double tolerance);
bool isClosed(const TriMesh& mesh);
std::vector<TriMesh> splitSolids(const TriMesh& mesh);
void orientOutward(TriMesh& mesh);
TriMesh prepare(TriMesh mesh);

}

class SolidAsset {
public:
    static std::shared_ptr<const SolidAsset> create(TriMesh mesh);
    static std::shared_ptr<const SolidAsset> decode(const QByteArray& data);
    static std::shared_ptr<const SolidAsset> find(const QString& key);

    const TriMesh& mesh() const { return mesh_; }
    const QString& key() const { return key_; }
    const QByteArray& encoded() const { return encoded_; }
    bool closed() const { return closed_; }
    const Aabb& bounds() const { return bounds_; }
    double volume() const { return volume_; }
    std::shared_ptr<const Mesh> renderMesh(double scale) const;

private:
    TriMesh mesh_;
    QString key_;
    QByteArray encoded_;
    bool closed_ = false;
    Aabb bounds_;
    double volume_ = 0.0;
    mutable std::mutex renderMutex_;
    mutable double renderScale_ = 0.0;
    mutable std::shared_ptr<const Mesh> render_;
};

class MeshSurface {
public:
    MeshSurface(const TriMesh& local, double scale, const Affine& world);
    static std::shared_ptr<const MeshSurface> cached(const std::shared_ptr<const SolidAsset>& asset, double scale, const Affine& world);

    bool contains(const Vec3& r) const;
    bool containsDirectional(const Vec3& r, const Vec3& u) const;
    double distance(const Vec3& r, const Vec3& u) const;
    const Aabb& bounds() const { return bounds_; }

private:
    struct Triangle {
        Vec3 a, b, c, normal;
    };
    struct Node {
        Aabb box;
        int first = 0;
        int count = 0;
        int left = -1;
        int right = -1;
    };
    struct Hit {
        double t = kInf;
        double cosine = 0.0;
        bool ambiguous = false;
    };

    int build(int first, int count);
    Hit nearest(const Vec3& r, const Vec3& u) const;

    std::vector<Triangle> triangles_;
    std::vector<Node> nodes_;
    Aabb bounds_;
    double epsilon_ = 1e-9;
};

}
