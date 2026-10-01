#include "gl/SoftRaster.h"

#include <QMatrix4x4>
#include <algorithm>
#include <cmath>
#include <limits>
#include <thread>
#include <atomic>

namespace keff {

namespace {

struct ScreenVertex {
    float x, y, iw;
    float wx, wy, wz;
    float r, g, b;
};

}

ViewBasis makeViewBasis(const OrbitCamera& c) {
    ViewBasis b;
    const float cp = std::cos(c.pitch), sp = std::sin(c.pitch);
    const QVector3D tgt(c.target.x(), c.target.y(), c.target.z() * c.zScale);
    b.eye = tgt + c.distance * QVector3D(std::sin(c.yaw) * cp, -std::cos(c.yaw) * cp, sp);
    b.forward = (tgt - b.eye).normalized();
    b.right = QVector3D::crossProduct(b.forward, QVector3D(0, 0, 1)).normalized();
    b.up = QVector3D::crossProduct(b.right, b.forward).normalized();
    return b;
}

QPointF projectPoint(const OrbitCamera& camera, const QVector3D& world, int width, int height) {
    const ViewBasis b = makeViewBasis(camera);
    const QVector3D d = QVector3D(world.x(), world.y(), world.z() * camera.zScale) - b.eye;
    const float xv = QVector3D::dotProduct(d, b.right);
    const float yv = QVector3D::dotProduct(d, b.up);
    const float zv = QVector3D::dotProduct(d, b.forward);
    if (zv < 0.01f) return QPointF(-1e6, -1e6);
    const float f = 1.0f / std::tan(camera.fovY * 0.5f);
    const float aspect = static_cast<float>(width) / std::max(1, height);
    return QPointF((f / aspect * xv / zv * 0.5f + 0.5f) * width, (1.0f - (f * yv / zv * 0.5f + 0.5f)) * height);
}

std::vector<RasterMesh> buildWaterCaps(const ReactorScene& scene, const OrbitCamera& camera) {
    std::vector<RasterMesh> caps;
    const ViewBasis basis = makeViewBasis(camera);
    float dx = -basis.forward.x(), dy = -basis.forward.y();
    const float len = std::max(1e-4f, std::sqrt(dx * dx + dy * dy));
    dx /= len;
    dy /= len;
    const QVector3D normal(dx, dy, 0.0f);
    const QVector3D rightH = QVector3D(basis.right.x(), basis.right.y(), 0.0f).normalized();
    auto add = [&](int material, const std::vector<std::pair<float, float>>& levels) {
        RasterMesh mesh;
        mesh.material = material;
        for (const auto& lv : levels) {
            mesh.vertices.push_back({rightH * (-lv.second) + QVector3D(0, 0, lv.first), normal});
            mesh.vertices.push_back({rightH * lv.second + QVector3D(0, 0, lv.first), normal});
        }
        for (size_t j = 0; j + 1 < levels.size(); ++j) {
            const uint32_t b0 = static_cast<uint32_t>(2 * j);
            mesh.indices.insert(mesh.indices.end(), {b0, b0 + 1, b0 + 3, b0, b0 + 3, b0 + 2});
        }
        caps.push_back(std::move(mesh));
    };
    const float R = ReactorScene::rpvInnerRadius();
    const float zTop = ReactorScene::waterTop();
    std::vector<std::pair<float, float>> levels;
    for (int j = 0; j < 14; ++j) {
        const float z = 0.77f + (1.35f - 0.77f) * static_cast<float>(j) / 14;
        const float k = (1.35f - z) / 0.58f;
        levels.push_back({z, R * std::sqrt(std::max(0.0f, 1.0f - k * k))});
    }
    for (int j = 0; j <= 40; ++j) levels.push_back({1.35f + (zTop - 1.35f) * static_cast<float>(j) / 40, R});
    add(scene.waterCapMaterial(), levels);
    std::vector<std::pair<float, float>> pool;
    for (int j = 0; j <= 12; ++j) pool.push_back({ReactorScene::poolBottom() + (ReactorScene::poolTop() - ReactorScene::poolBottom()) * static_cast<float>(j) / 12, ReactorScene::poolRadius()});
    add(scene.poolCapMaterial(), pool);
    return caps;
}

QPointF SoftRaster::project(const QVector3D& world) const { return projectPoint(camera_, world, width_, height_); }

QImage SoftRaster::render(const ReactorScene& scene, const OrbitCamera& camera, const RasterOptions& opt) {
    camera_ = camera;
    width_ = std::max(16, opt.width);
    height_ = std::max(16, opt.height);
    const size_t pixels = static_cast<size_t>(width_) * height_;
    depth_.assign(pixels, std::numeric_limits<float>::infinity());
    ids_.assign(pixels, 255);
    color_.assign(pixels * 3, 0.0f);

    for (int y = 0; y < (opt.idsOnly ? 0 : height_); ++y) {
        const float t = static_cast<float>(y) / std::max(1, height_ - 1);
        const float r = (opt.backgroundTop.redF() * (1 - t) + opt.backgroundBottom.redF() * t);
        const float g = (opt.backgroundTop.greenF() * (1 - t) + opt.backgroundBottom.greenF() * t);
        const float bl = (opt.backgroundTop.blueF() * (1 - t) + opt.backgroundBottom.blueF() * t);
        float* row = &color_[static_cast<size_t>(y) * width_ * 3];
        for (int x = 0; x < width_; ++x) {
            row[3 * x] = r;
            row[3 * x + 1] = g;
            row[3 * x + 2] = bl;
        }
    }

    const ViewBasis basis = makeViewBasis(camera);
    const float f = 1.0f / std::tan(camera.fovY * 0.5f);
    const float aspect = static_cast<float>(width_) / height_;
    const QVector3D lightDir = QVector3D(-0.35f, 0.55f, 0.75f).normalized();
    const QVector3D halfVec = (lightDir + QVector3D(0, 0, 1)).normalized();
    const float cutX = ReactorScene::cutawayDirX(), cutY = ReactorScene::cutawayDirY();
    const float cutCos = std::cos(ReactorScene::cutawayHalfAngle());
    const auto& materials = scene.materials();

    struct Tri {
        ScreenVertex v[3];
        int material;
        float sortDepth;
    };

    auto prepareMesh = [&](const RasterMesh& mesh, std::vector<Tri>& out, std::vector<ScreenVertex>& cache) {
        const RasterMaterial& mat = materials[static_cast<size_t>(mesh.material)];
        cache.resize(mesh.vertices.size());
        const float glow = mat.emissiveBase + mat.emissivePower * opt.power;
        const bool selected = mat.part == opt.selectedPart && mat.part != 255;
        const bool hovered = mat.part == opt.hoverPart && mat.part != 255 && !selected;
        for (size_t i = 0; i < mesh.vertices.size(); ++i) {
            const RasterVertex& rv = mesh.vertices[i];
            const QVector3D p = rv.position + mesh.offset;
            const QVector3D d = QVector3D(p.x(), p.y(), p.z() * camera.zScale) - basis.eye;
            const float xv = QVector3D::dotProduct(d, basis.right);
            const float yv = QVector3D::dotProduct(d, basis.up);
            const float zv = QVector3D::dotProduct(d, basis.forward);
            ScreenVertex sv{};
            if (zv < 0.05f) {
                sv.iw = -1.0f;
                cache[i] = sv;
                continue;
            }
            sv.iw = 1.0f / zv;
            sv.x = (f / aspect * xv * sv.iw * 0.5f + 0.5f) * width_;
            sv.y = (1.0f - (f * yv * sv.iw * 0.5f + 0.5f)) * height_;
            sv.wx = p.x();
            sv.wy = p.y();
            sv.wz = p.z();
            const QVector3D nz(rv.normal.x(), rv.normal.y(), rv.normal.z() / std::max(0.2f, camera.zScale));
            const QVector3D nn = nz.normalized();
            QVector3D n(QVector3D::dotProduct(nn, basis.right), QVector3D::dotProduct(nn, basis.up), -QVector3D::dotProduct(nn, basis.forward));
            if (n.z() < 0) n = -n;
            const float diff = std::max(0.0f, QVector3D::dotProduct(n, lightDir));
            const float spec = std::pow(std::max(0.0f, QVector3D::dotProduct(n, halfVec)), 30.0f) * mat.specular;
            const float rim = std::pow(1.0f - std::min(1.0f, n.z()), 3.0f) * 0.14f;
            float r = mat.base.redF() * (0.36f + 0.64f * diff) + spec + rim * 0.5f;
            float g = mat.base.greenF() * (0.36f + 0.64f * diff) + spec + rim * 0.65f;
            float b = mat.base.blueF() * (0.36f + 0.64f * diff) + spec + rim * 0.9f;
            if (glow > 0.0f) {
                r += mat.emissive.redF() * glow;
                g += mat.emissive.greenF() * glow;
                b += mat.emissive.blueF() * glow;
            }
            if (selected) {
                r = r * 0.88f + 0.14f;
                g = g * 0.88f + 0.10f;
                b = b * 0.88f + 0.01f;
            } else if (hovered) {
                r += 0.08f;
                g += 0.08f;
                b += 0.08f;
            }
            sv.r = r;
            sv.g = g;
            sv.b = b;
            cache[i] = sv;
        }
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const ScreenVertex& a = cache[mesh.indices[i]];
            const ScreenVertex& b = cache[mesh.indices[i + 1]];
            const ScreenVertex& c = cache[mesh.indices[i + 2]];
            if (a.iw < 0 || b.iw < 0 || c.iw < 0) continue;
            Tri t;
            t.v[0] = a;
            t.v[1] = b;
            t.v[2] = c;
            t.material = mesh.material;
            t.sortDepth = (1.0f / a.iw + 1.0f / b.iw + 1.0f / c.iw) / 3.0f;
            out.push_back(t);
        }
    };

    auto rasterize = [&](const Tri& t, bool translucent, float alphaScale, int rowMin, int rowMax) {
        const RasterMaterial& mat = materials[static_cast<size_t>(t.material)];
        const ScreenVertex &a = t.v[0], &b = t.v[1], &c = t.v[2];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::fabs(area) < 1e-5f) return;
        const int minX = std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x}))));
        const int maxX = std::min(width_ - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
        const int minY = std::max(rowMin, static_cast<int>(std::floor(std::min({a.y, b.y, c.y}))));
        const int maxY = std::min(rowMax - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
        if (minX > maxX || minY > maxY) return;
        const float invArea = 1.0f / area;
        const bool doCut = opt.cutaway && mat.cutaway;
        const float cutLimit = mat.cutTop;
        float alpha = mat.alpha;
        if (translucent) alpha = std::min(0.75f, alpha * alphaScale);
        const bool pick = mat.pickable && mat.part != 255 && (!translucent || mat.alpha >= 0.15f);
        const uint8_t partId = static_cast<uint8_t>(mat.part);
        for (int y = minY; y <= maxY; ++y) {
            const float py = y + 0.5f;
            for (int x = minX; x <= maxX; ++x) {
                const float px = x + 0.5f;
                const float w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) * invArea;
                const float w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) * invArea;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
                const float i0 = w0 * a.iw, i1 = w1 * b.iw, i2 = w2 * c.iw;
                const float iw = i0 + i1 + i2;
                if (iw <= 0) continue;
                const float depth = 1.0f / iw;
                const size_t idx = static_cast<size_t>(y) * width_ + x;
                if (depth >= depth_[idx]) continue;
                if (doCut) {
                    const float wx = (i0 * a.wx + i1 * b.wx + i2 * c.wx) * depth;
                    const float wy = (i0 * a.wy + i1 * b.wy + i2 * c.wy) * depth;
                    const float wz = (i0 * a.wz + i1 * b.wz + i2 * c.wz) * depth;
                    if (wz < cutLimit) {
                        const float wr = std::sqrt(wx * wx + wy * wy);
                        if (wr > 1e-4f && wx * cutX + wy * cutY > cutCos * wr) continue;
                    }
                }
                const float r = (i0 * a.r + i1 * b.r + i2 * c.r) * depth;
                const float g = (i0 * a.g + i1 * b.g + i2 * c.g) * depth;
                const float bl = (i0 * a.b + i1 * b.b + i2 * c.b) * depth;
                float* px3 = &color_[idx * 3];
                if (!translucent) {
                    px3[0] = r;
                    px3[1] = g;
                    px3[2] = bl;
                    depth_[idx] = depth;
                    ids_[idx] = pick ? partId : 255;
                    idDepth_[idx] = depth;
                } else {
                    px3[0] = px3[0] * (1 - alpha) + r * alpha;
                    px3[1] = px3[1] * (1 - alpha) + g * alpha;
                    px3[2] = px3[2] * (1 - alpha) + bl * alpha;
                    if (pick && depth < idDepth_[idx]) {
                        ids_[idx] = partId;
                        idDepth_[idx] = depth;
                    }
                }
            }
        }
    };

    std::vector<Tri> tris;
    std::vector<ScreenVertex> cache;
    for (const RasterMesh& mesh : scene.opaque()) prepareMesh(mesh, tris, cache);
    std::vector<Tri> glass;
    for (const RasterMesh& mesh : scene.translucent()) prepareMesh(mesh, glass, cache);

    if (opt.cutaway)
        for (const RasterMesh& capMesh : buildWaterCaps(scene, camera)) prepareMesh(capMesh, glass, cache);
    std::sort(glass.begin(), glass.end(), [](const Tri& l, const Tri& r) { return l.sortDepth > r.sortDepth; });
    const float alphaScale = 1.0f + 1.4f * opt.power;
    idDepth_.assign(pixels, std::numeric_limits<float>::infinity());

    auto renderBand = [&](int rowMin, int rowMax) {
        for (const Tri& t : tris) rasterize(t, false, 1.0f, rowMin, rowMax);
        for (int y = rowMin; y < rowMax; ++y) {
            const size_t o = static_cast<size_t>(y) * width_;
            std::copy(depth_.begin() + o, depth_.begin() + o + width_, idDepth_.begin() + o);
        }
        for (const Tri& t : glass) {
            const RasterMaterial& mat = materials[static_cast<size_t>(t.material)];
            rasterize(t, true, mat.emissivePower > 0.0f ? alphaScale : 1.0f, rowMin, rowMax);
        }
    };

    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, 16);
    if (threads <= 1 || height_ < 96) {
        renderBand(0, height_);
    } else {
        const int bands = std::min(height_ / 8, threads * 3);
        std::atomic<int> next{0};
        auto worker = [&] {
            for (;;) {
                const int b = next.fetch_add(1);
                if (b >= bands) break;
                const int y0 = static_cast<int>(static_cast<long long>(height_) * b / bands);
                const int y1 = static_cast<int>(static_cast<long long>(height_) * (b + 1) / bands);
                renderBand(y0, y1);
            }
        };
        std::vector<std::thread> pool;
        for (int i = 1; i < threads; ++i) pool.emplace_back(worker);
        worker();
        for (auto& th : pool) th.join();
    }

    if (opt.selectedPart != 255 && !opt.idsOnly) {
        const int th = std::max(1, width_ / 420);
        std::vector<uint8_t> edge(pixels, 0);
        for (int y = th; y < height_ - th; ++y)
            for (int x = th; x < width_ - th; ++x) {
                const size_t i = static_cast<size_t>(y) * width_ + x;
                if (ids_[i] != opt.selectedPart) continue;
                if (ids_[i - th] != opt.selectedPart || ids_[i + th] != opt.selectedPart || ids_[i - static_cast<size_t>(th) * width_] != opt.selectedPart || ids_[i + static_cast<size_t>(th) * width_] != opt.selectedPart) edge[i] = 1;
            }
        for (size_t i = 0; i < pixels; ++i)
            if (edge[i]) {
                color_[i * 3] = 1.0f;
                color_[i * 3 + 1] = 0.72f;
                color_[i * 3 + 2] = 0.10f;
            }
    }

    if (opt.idsOnly) return QImage();
    QImage image(width_, height_, QImage::Format_RGB32);
    for (int y = 0; y < height_; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        const float* src = &color_[static_cast<size_t>(y) * width_ * 3];
        for (int x = 0; x < width_; ++x) {
            const int r = std::clamp(static_cast<int>(src[3 * x] * 255.0f + 0.5f), 0, 255);
            const int g = std::clamp(static_cast<int>(src[3 * x + 1] * 255.0f + 0.5f), 0, 255);
            const int b = std::clamp(static_cast<int>(src[3 * x + 2] * 255.0f + 0.5f), 0, 255);
            line[x] = qRgb(r, g, b);
        }
    }
    return image;
}

}
