#include "gl/Viewport3D.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "app/LengthUnits.h"

#include "app/Theme.h"

namespace keff {

namespace {

constexpr double kFov = 40.0;
constexpr int kMaxClip = 8;
constexpr const char* kShapeMime = "application/x-keff-shape";

const char* kMeshVertex = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
out vec3 vWorld;
out vec3 vNormal;
void main() {
    vec4 w = uModel * vec4(aPos, 1.0);
    vWorld = w.xyz;
    vNormal = mat3(uModel) * aNormal;
    gl_Position = uProj * uView * w;
}
)";

const char* kMeshFragment = R"(#version 330 core
in vec3 vWorld;
in vec3 vNormal;
uniform mat4 uView;
uniform vec4 uColor;
uniform int uCap;
uniform int uUnlit;
uniform int uClipCount;
uniform int uSkip;
uniform mat4 uClipInv[8];
uniform int uClipKind[8];
uniform vec4 uClipParam[8];
uniform int uSolidKind;
uniform mat4 uSolidInv;
uniform vec4 uSolidParam;
out vec4 fragColor;

bool inside(int kind, vec4 q, vec3 p, float e) {
    float x = p.x;
    float y = p.y;
    float z = p.z;
    if (kind == 0) return abs(x) <= q.x * 0.5 + e && abs(y) <= q.y * 0.5 + e && z >= -e && z <= q.z + e;
    if (kind == 1) return length(p - vec3(0.0, 0.0, q.x)) <= q.x + e;
    if (kind == 2) return length(p.xy) <= q.x + e && z >= -e && z <= q.y + e;
    if (kind == 3) {
        float r = mix(q.x, q.y, clamp(z / q.z, 0.0, 1.0));
        return z >= -e && z <= q.z + e && length(p.xy) <= r + e;
    }
    if (kind == 4) {
        float lim = q.z * (1.0 - 2.0 * abs(x) / q.x);
        return abs(y) <= q.y * 0.5 + e && z >= -e && z <= lim + e;
    }
    if (kind == 5) return length(p) <= q.x + e && z >= -e;
    if (kind == 6) {
        float f = 1.0 - z / q.z;
        return z >= -e && z <= q.z + e && abs(x) <= q.x * 0.5 * f + e && abs(y) <= q.y * 0.5 * f + e;
    }
    if (kind == 7) {
        vec2 a = abs(p.xy);
        return z >= -e && z <= q.y + e && a.y <= q.x * 0.8660254 + e && a.x * 0.8660254 + a.y * 0.5 <= q.x * 0.8660254 + e;
    }
    float rr = length(p.xy);
    return z >= -e && z <= q.z + e && rr <= q.x + e && rr >= q.y - e;
}

void main() {
    float margin = uCap == 1 ? -1.0e-4 : 0.0;
    for (int i = 0; i < uClipCount; i++) {
        if (i == uSkip) continue;
        vec3 lp = (uClipInv[i] * vec4(vWorld, 1.0)).xyz;
        if (inside(uClipKind[i], uClipParam[i], lp, margin)) discard;
    }
    if (uSolidKind >= 0) {
        vec3 sp = (uSolidInv * vec4(vWorld, 1.0)).xyz;
        if (!inside(uSolidKind, uSolidParam, sp, 2.0e-4)) discard;
    }
    if (uUnlit == 1) {
        fragColor = uColor;
        return;
    }
    vec3 n = normalize(vNormal);
    if (uCap == 1) n = -n;
    vec3 nv = normalize(mat3(uView) * n);
    vec3 light = normalize(vec3(0.35, 0.45, 0.8));
    float diff = max(dot(nv, light), 0.0);
    float spec = pow(max(dot(reflect(-light, nv), vec3(0.0, 0.0, 1.0)), 0.0), 28.0);
    float shade = 0.34 + 0.66 * diff;
    fragColor = vec4(uColor.rgb * shade + vec3(0.10) * spec, uColor.a);
}
)";

const char* kLineVertex = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
uniform mat4 uMVP;
out vec4 vColor;
void main() {
    vColor = aColor;
    gl_Position = uMVP * vec4(aPos, 1.0);
}
)";

const char* kLineFragment = R"(#version 330 core
in vec4 vColor;
out vec4 fragColor;
void main() { fragColor = vColor; }
)";

const char* kBgVertex = R"(#version 330 core
out float vT;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vT = 1.0 - p.y * 0.5;
    gl_Position = vec4(p * 2.0 - 1.0, 0.999, 1.0);
}
)";

const char* kBgFragment = R"(#version 330 core
in float vT;
uniform vec3 uTop;
uniform vec3 uBottom;
out vec4 fragColor;
void main() { fragColor = vec4(mix(uTop, uBottom, clamp(vT, 0.0, 1.0)), 1.0); }
)";

QMatrix4x4 toMatrix(const Affine& a) {
    const auto& m = a.linear.m;
    return QMatrix4x4(float(m[0][0]), float(m[0][1]), float(m[0][2]), float(a.translation.x), float(m[1][0]), float(m[1][1]),
                      float(m[1][2]), float(a.translation.y), float(m[2][0]), float(m[2][1]), float(m[2][2]),
                      float(a.translation.z), 0.f, 0.f, 0.f, 1.f);
}

QColor mix(const QColor& a, const QColor& b, double t) {
    return QColor::fromRgbF(a.redF() * (1 - t) + b.redF() * t, a.greenF() * (1 - t) + b.greenF() * t,
                            a.blueF() * (1 - t) + b.blueF() * t, a.alphaF() * (1 - t) + b.alphaF() * t);
}

Aabb transformedBox(const Aabb& local, const Affine& world) {
    Aabb out;
    for (int i = 0; i < 8; ++i) {
        const Vec3 corner{(i & 1) ? local.hi.x : local.lo.x, (i & 2) ? local.hi.y : local.lo.y, (i & 4) ? local.hi.z : local.lo.z};
        out.expand(world.apply(corner));
    }
    return out;
}

bool rayBox(const Ray& ray, const Aabb& box, double* tNear) {
    double t0 = 0.0, t1 = kInf;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(ray.direction[i]) < 1e-12) {
            if (ray.origin[i] < box.lo[i] || ray.origin[i] > box.hi[i]) return false;
            continue;
        }
        double a = (box.lo[i] - ray.origin[i]) / ray.direction[i];
        double b = (box.hi[i] - ray.origin[i]) / ray.direction[i];
        if (a > b) std::swap(a, b);
        t0 = std::max(t0, a);
        t1 = std::min(t1, b);
        if (t0 > t1) return false;
    }
    *tNear = t0;
    return true;
}

double rayMesh(const Ray& ray, const Mesh& mesh, const Affine& world) {
    const Affine inv = world.inverse();
    const Vec3 o = inv.apply(ray.origin);
    const Vec3 d = inv.applyDirection(ray.direction);
    double best = kInf;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vec3 a = mesh.position(mesh.indices[i]);
        const Vec3 e1 = mesh.position(mesh.indices[i + 1]) - a;
        const Vec3 e2 = mesh.position(mesh.indices[i + 2]) - a;
        const Vec3 pv = d.cross(e2);
        const double det = e1.dot(pv);
        if (std::abs(det) < 1e-14) continue;
        const Vec3 tv = o - a;
        const double u = tv.dot(pv) / det;
        if (u < 0.0 || u > 1.0) continue;
        const Vec3 qv = tv.cross(e1);
        const double v = d.dot(qv) / det;
        if (v < 0.0 || u + v > 1.0) continue;
        const double t = e2.dot(qv) / det;
        if (t > 1e-9 && t < best) best = t;
    }
    return best;
}

struct LineBatch {
    std::vector<float> data;
    void add(const Vec3& a, const Vec3& b, const QColor& c, float alphaA = 1.f, float alphaB = 1.f) {
        data.insert(data.end(), {float(a.x), float(a.y), float(a.z), float(c.redF()), float(c.greenF()), float(c.blueF()),
                                 float(c.alphaF()) * alphaA, float(b.x), float(b.y), float(b.z), float(c.redF()),
                                 float(c.greenF()), float(c.blueF()), float(c.alphaF()) * alphaB});
    }
};

double niceStep(double raw) {
    const double base = std::pow(10.0, std::floor(std::log10(raw)));
    const double f = raw / base;
    if (f < 1.5) return base;
    if (f < 3.5) return 2.0 * base;
    if (f < 7.5) return 5.0 * base;
    return 10.0 * base;
}

}

class OverlayWidget : public QWidget {
public:
    explicit OverlayWidget(Viewport3D* owner) : QWidget(owner), owner_(owner) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TranslucentBackground);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        owner_->paintOverlay(p);
    }

private:
    Viewport3D* owner_;
};

Viewport3D::Viewport3D(Document* document, QWidget* parent) : QOpenGLWidget(parent), doc_(document) {
    overlay_ = new OverlayWidget(this);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setMinimumSize(320, 240);
    connect(doc_, &Document::projectChanged, this, qOverload<>(&QWidget::update));
    connect(doc_, &Document::selectionChanged, this, qOverload<>(&QWidget::update));
    connect(doc_, &Document::playbackTimeChanged, this, qOverload<>(&QWidget::update));
}

Viewport3D::~Viewport3D() {
    if (!glReady_) return;
    makeCurrent();
    for (auto& [ptr, gm] : gpuMeshes_) {
        glDeleteBuffers(1, &gm.vbo);
        glDeleteBuffers(1, &gm.ebo);
        glDeleteVertexArrays(1, &gm.vao);
    }
    glDeleteBuffers(1, &lineVbo_);
    glDeleteVertexArrays(1, &lineVao_);
    glDeleteVertexArrays(1, &bgVao_);
    meshProgram_.reset();
    lineProgram_.reset();
    bgProgram_.reset();
    doneCurrent();
}

void Viewport3D::setAlignMode(bool enabled) {
    alignMode_ = enabled;
    update();
}

void Viewport3D::setSnapSize(double value) {
    snap_ = std::max(value, 1e-6);
    emit snapChanged(snap_);
    update();
}

void Viewport3D::initializeGL() {
    initializeOpenGLFunctions();
    meshProgram_ = std::make_unique<QOpenGLShaderProgram>();
    meshProgram_->addShaderFromSourceCode(QOpenGLShader::Vertex, kMeshVertex);
    meshProgram_->addShaderFromSourceCode(QOpenGLShader::Fragment, kMeshFragment);
    meshProgram_->link();
    lineProgram_ = std::make_unique<QOpenGLShaderProgram>();
    lineProgram_->addShaderFromSourceCode(QOpenGLShader::Vertex, kLineVertex);
    lineProgram_->addShaderFromSourceCode(QOpenGLShader::Fragment, kLineFragment);
    lineProgram_->link();
    glGenVertexArrays(1, &lineVao_);
    glGenBuffers(1, &lineVbo_);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    glGenVertexArrays(1, &bgVao_);
    glReady_ = true;
}

void Viewport3D::resizeGL(int, int) {}

QMatrix4x4 Viewport3D::viewMatrix() const {
    QMatrix4x4 v;
    const QVector3D e(float(eye().x), float(eye().y), float(eye().z));
    v.lookAt(e, QVector3D(float(target_.x), float(target_.y), float(target_.z)), QVector3D(0, 0, 1));
    return v;
}

QMatrix4x4 Viewport3D::projectionMatrix() const {
    QMatrix4x4 p;
    const float aspect = height() > 0 ? float(width()) / float(height()) : 1.f;
    p.perspective(float(kFov), aspect, float(std::max(distance_ * 0.01, 0.005)), float(distance_ * 400.0 + 1000.0));
    return p;
}

Vec3 Viewport3D::eye() const {
    const double y = radians(yaw_), p = radians(pitch_);
    return target_ + Vec3{std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)} * distance_;
}

Ray Viewport3D::rayAt(const QPointF& pos) const {
    const QMatrix4x4 inv = (projectionMatrix() * viewMatrix()).inverted();
    const float nx = float(2.0 * pos.x() / width() - 1.0);
    const float ny = float(1.0 - 2.0 * pos.y() / height());
    QVector4D a = inv * QVector4D(nx, ny, -1.f, 1.f);
    QVector4D b = inv * QVector4D(nx, ny, 1.f, 1.f);
    a /= a.w();
    b /= b.w();
    const Vec3 o{a.x(), a.y(), a.z()};
    return {o, (Vec3{b.x(), b.y(), b.z()} - o).normalized()};
}

QPointF Viewport3D::project(const Vec3& p, bool* visible) const {
    const QVector4D clip = projectionMatrix() * viewMatrix() * QVector4D(float(p.x), float(p.y), float(p.z), 1.f);
    if (visible) *visible = clip.w() > 1e-6f;
    const float w = clip.w() == 0.f ? 1e-6f : clip.w();
    return {(clip.x() / w * 0.5 + 0.5) * width(), (1.0 - (clip.y() / w * 0.5 + 0.5)) * height()};
}

QColor Viewport3D::colorFor(const Body& owner) const {
    if (owner.isHoleLike()) return QColor(0xe5, 0x53, 0x4b);
    if (!owner.material.isAssigned()) return QColor(0x9a, 0x9a, 0x9a);
    const QString label = owner.material.label();
    const uint h = qHash(label) % 360;
    return QColor::fromHsv(int(h), 80, 200);
}

void Viewport3D::gather(const Body& body, const Affine& parent, const std::vector<int>& cutters, int topId, const Body* owner) {
    const Affine world = parent * scene::localAffine(body);
    if (body.kind == BodyKind::Group) {
        std::vector<int> nextCutters = cutters;
        for (const Body& c : body.children) {
            if (!c.isHoleLike()) continue;
            std::vector<LeafInstance> leaves;
            scene::collectLeaves(c, world, leaves);
            for (const LeafInstance& leaf : leaves) {
                RenderItem item;
                item.body = leaf.body;
                item.topId = topId;
                item.kind = leaf.body->primitive;
                item.params = leaf.body->params;
                item.mesh = scene::meshFor(*leaf.body);
                item.world = leaf.world;
                item.hole = true;
                item.groupedHole = true;
                item.bounds = transformedBox(scene::localBoundsOf(*leaf.body), item.world);
                if (item.kind == PrimitiveKind::Mesh) item.groupedHole = false;
                else nextCutters.push_back(int(items_.size()));
                items_.push_back(std::move(item));
            }
        }
        if (nextCutters.size() > std::size_t(kMaxClip)) nextCutters.resize(kMaxClip);
        const Body* groupOwner = owner ? owner : &body;
        for (const Body& c : body.children)
            if (!c.isHoleLike()) gather(c, world, nextCutters, topId, groupOwner);
        return;
    }
    RenderItem item;
    item.body = &body;
    item.topId = topId;
    item.world = world;
    if (body.kind == BodyKind::Primitive) {
        item.kind = body.primitive;
        item.params = body.params;
        item.mesh = scene::meshFor(body);
        item.hole = body.isHoleLike();
        item.cutters = cutters;
        const Body& materialOwner = owner ? *owner : body;
        item.color = colorFor(materialOwner);
        item.source = materialOwner.source.enabled || body.source.enabled;
        item.bounds = transformedBox(scene::localBoundsOf(body), world);
        items_.push_back(std::move(item));
        return;
    }
    const double size = std::clamp(distance_ * 0.012, 0.25, 50.0);
    item.marker = true;
    item.source = true;
    item.color = QColor(0xff, 0xb7, 0x1b);
    const Vec3 origin = world.apply({});
    if (body.kind == BodyKind::PointSource) {
        item.kind = PrimitiveKind::Sphere;
        item.params = {size, 0, 0, 0};
        item.mesh = scene::meshFor(item.kind, item.params);
        item.world = Affine::translationOnly(origin - Vec3{0, 0, size});
        item.bounds = transformedBox(primitives::localBounds(item.kind, item.params), item.world);
        items_.push_back(std::move(item));
        return;
    }
    const Vec3 dir = world.applyDirection(body.source.direction).normalized();
    const Vec3 zAxis{0, 0, 1};
    Vec3 axis = zAxis.cross(dir);
    const double s = axis.norm();
    Mat3 rot = Mat3::identity();
    if (s > 1e-9) rot = Mat3::rotationAxisAngle(axis, std::atan2(s, zAxis.dot(dir)));
    else if (dir.z < 0) rot = Mat3::rotationX(kPi);
    const double length = size * 10.0;
    RenderItem shaft = item;
    shaft.kind = PrimitiveKind::Cylinder;
    shaft.params = {size * 0.22, length, 0, 0};
    shaft.mesh = scene::meshFor(shaft.kind, shaft.params);
    shaft.world = {rot, origin};
    shaft.bounds = transformedBox(primitives::localBounds(shaft.kind, shaft.params), shaft.world);
    RenderItem head = item;
    head.kind = PrimitiveKind::Cone;
    head.params = {size * 0.7, 0, size * 2.0, 0};
    head.mesh = scene::meshFor(head.kind, head.params);
    head.world = {rot, origin + dir * length};
    head.bounds = transformedBox(primitives::localBounds(head.kind, head.params), head.world);
    RenderItem dot = item;
    dot.kind = PrimitiveKind::Sphere;
    dot.params = {size * 0.6, 0, 0, 0};
    dot.mesh = scene::meshFor(dot.kind, dot.params);
    dot.world = Affine::translationOnly(origin - Vec3{0, 0, size * 0.6});
    dot.bounds = transformedBox(primitives::localBounds(dot.kind, dot.params), dot.world);
    items_.push_back(std::move(shaft));
    items_.push_back(std::move(head));
    items_.push_back(std::move(dot));
}

void Viewport3D::buildItems() {
    const Project& current = doc_->project();
    if (itemsBuilt_ && itemsRevision_ == doc_->bodiesRevision() && itemsTime_ == doc_->playbackTime() && itemsDistance_ == distance_ && itemsProject_ == &current) return;
    itemsBuilt_ = true;
    itemsRevision_ = doc_->bodiesRevision();
    itemsTime_ = doc_->playbackTime();
    itemsDistance_ = distance_;
    itemsProject_ = &current;
    items_.clear();
    const Project& project = doc_->project();
    const double t = doc_->playbackTime();
    for (const Body& top : project.bodies) {
        if (!top.visible) continue;
        const Affine pose = scene::motionAffine(top, t);
        gather(top, pose, {}, top.id, nullptr);
    }
}

GpuMesh& Viewport3D::gpuMesh(const std::shared_ptr<const Mesh>& mesh) {
    auto it = gpuMeshes_.find(mesh.get());
    if (it != gpuMeshes_.end()) return it->second;
    if (gpuMeshes_.size() > 300) {
        for (auto& [ptr, gm] : gpuMeshes_) {
            glDeleteBuffers(1, &gm.vbo);
            glDeleteBuffers(1, &gm.ebo);
            glDeleteVertexArrays(1, &gm.vao);
        }
        gpuMeshes_.clear();
    }
    GpuMesh gm;
    gm.keepAlive = mesh;
    gm.indexCount = int(mesh->indices.size());
    glGenVertexArrays(1, &gm.vao);
    glGenBuffers(1, &gm.vbo);
    glGenBuffers(1, &gm.ebo);
    glBindVertexArray(gm.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gm.vbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(mesh->vertices.size() * sizeof(float)), mesh->vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gm.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(mesh->indices.size() * sizeof(std::uint32_t)), mesh->indices.data(),
                 GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    return gpuMeshes_.emplace(mesh.get(), std::move(gm)).first->second;
}

void Viewport3D::setupClip(const RenderItem& item, int skipSlot) {
    QMatrix4x4 inv[kMaxClip];
    int kinds[kMaxClip] = {};
    QVector4D params[kMaxClip];
    const int count = std::min<int>(int(item.cutters.size()), kMaxClip);
    for (int i = 0; i < count; ++i) {
        const RenderItem& h = items_[std::size_t(item.cutters[std::size_t(i)])];
        inv[i] = toMatrix(h.world.inverse());
        kinds[i] = static_cast<int>(h.kind);
        params[i] = QVector4D(float(h.params[0]), float(h.params[1]), float(h.params[2]), float(h.params[3]));
    }
    auto& prog = *meshProgram_;
    prog.setUniformValue("uClipCount", count);
    prog.setUniformValue("uSkip", skipSlot);
    if (count > 0) {
        prog.setUniformValueArray("uClipInv", inv, count);
        prog.setUniformValueArray("uClipKind", kinds, count);
        prog.setUniformValueArray("uClipParam", params, count);
    }
}

void Viewport3D::drawItem(const RenderItem& item, bool capPass, int cutterSkip, const RenderItem* solid) {
    auto& prog = *meshProgram_;
    GpuMesh& gm = gpuMesh(item.mesh);
    prog.setUniformValue("uModel", toMatrix(item.world));
    glFrontFace(item.world.linear.determinant() < 0.0 ? GL_CW : GL_CCW);
    glCullFace(capPass ? GL_FRONT : GL_BACK);
    prog.setUniformValue("uCap", capPass ? 1 : 0);
    if (solid) {
        prog.setUniformValue("uSolidKind", static_cast<int>(solid->kind));
        prog.setUniformValue("uSolidInv", toMatrix(solid->world.inverse()));
        prog.setUniformValue("uSolidParam", QVector4D(float(solid->params[0]), float(solid->params[1]), float(solid->params[2]),
                                                      float(solid->params[3])));
        setupClip(*solid, cutterSkip);
    } else {
        prog.setUniformValue("uSolidKind", -1);
        setupClip(item, -1);
    }
    glBindVertexArray(gm.vao);
    glDrawElements(GL_TRIANGLES, gm.indexCount, GL_UNSIGNED_INT, nullptr);
}

void Viewport3D::drawLines(const std::vector<float>& data, GLenum mode) {
    if (data.empty()) return;
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(data.size() * sizeof(float)), data.data(), GL_STREAM_DRAW);
    glDrawArrays(mode, 0, GLsizei(data.size() / 7));
}

void Viewport3D::drawBackground() {
    if (!bgProgram_) {
        bgProgram_ = std::make_unique<QOpenGLShaderProgram>();
        bgProgram_->addShaderFromSourceCode(QOpenGLShader::Vertex, kBgVertex);
        bgProgram_->addShaderFromSourceCode(QOpenGLShader::Fragment, kBgFragment);
        bgProgram_->link();
    }
    const auto& pal = theme::palette();
    bgProgram_->bind();
    bgProgram_->setUniformValue("uTop", QVector3D(float(pal.viewportTop.redF()), float(pal.viewportTop.greenF()), float(pal.viewportTop.blueF())));
    bgProgram_->setUniformValue("uBottom", QVector3D(float(pal.viewportBottom.redF()), float(pal.viewportBottom.greenF()), float(pal.viewportBottom.blueF())));
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(bgVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
    bgProgram_->release();
}

void Viewport3D::drawGrid() {
    const double step = LengthUnits::instance().read(niceStep(LengthUnits::instance().show(distance_) / 7.0));
    const int half = 24;
    const double radius = step * half;
    const double cx = std::round(target_.x / step) * step;
    const double cy = std::round(target_.y / step) * step;
    LineBatch batch;
    const QColor minor(0x9a, 0xa6, 0xb8, 40);
    const QColor major(0xb4, 0xc0, 0xd2, 85);
    for (int i = -half; i <= half; ++i) {
        const double x = cx + i * step;
        const double y = cy + i * step;
        const bool isMajorX = std::llround(x / step) % 5 == 0;
        const bool isMajorY = std::llround(y / step) % 5 == 0;
        const bool xAxis = std::abs(y) < step * 0.01;
        const bool yAxis = std::abs(x) < step * 0.01;
        auto fade = [&](double along) { return float(std::pow(std::max(0.0, 1.0 - std::abs(along) / radius), 1.4)); };
        QColor cx1 = yAxis ? QColor(0x5b, 0xb9, 0x74, 170) : (isMajorX ? major : minor);
        QColor cy1 = xAxis ? QColor(0xe5, 0x53, 0x4b, 170) : (isMajorY ? major : minor);
        const int segs = 6;
        for (int s = 0; s < segs; ++s) {
            const double a0 = -radius + 2.0 * radius * s / segs, a1 = -radius + 2.0 * radius * (s + 1) / segs;
            batch.add({x, cy + a0, 0}, {x, cy + a1, 0}, cx1, fade(x - cx) * fade(a0), fade(x - cx) * fade(a1));
            batch.add({cx + a0, y, 0}, {cx + a1, y, 0}, cy1, fade(y - cy) * fade(a0), fade(y - cy) * fade(a1));
        }
    }
    lineProgram_->bind();
    lineProgram_->setUniformValue("uMVP", cachedProj_ * cachedView_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    drawLines(batch.data, GL_LINES);
    glDepthMask(GL_TRUE);
    lineProgram_->release();
}

void Viewport3D::drawSelectionBox(const Aabb& box) {
    if (!box.valid()) return;
    const QColor c = theme::palette().accent;
    LineBatch batch;
    const double ext = std::max({box.size().x, box.size().y, box.size().z}) * 0.0;
    Vec3 p[8];
    for (int i = 0; i < 8; ++i)
        p[i] = {(i & 1) ? box.hi.x + ext : box.lo.x - ext, (i & 2) ? box.hi.y + ext : box.lo.y - ext, (i & 4) ? box.hi.z + ext : box.lo.z - ext};
    for (int i = 0; i < 8; ++i)
        for (int axis = 0; axis < 3; ++axis) {
            const int j = i ^ (1 << axis);
            if (j > i) {
                const Vec3 a = p[i], b = p[j];
                const Vec3 d = (b - a) * 0.22;
                batch.add(a, a + d, c);
                batch.add(b, b - d, c);
                const QColor faint(c.red(), c.green(), c.blue(), 70);
                batch.add(a + d, b - d, faint);
            }
        }
    lineProgram_->bind();
    lineProgram_->setUniformValue("uMVP", cachedProj_ * cachedView_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    drawLines(batch.data, GL_LINES);
    glEnable(GL_DEPTH_TEST);
    lineProgram_->release();
}

double Viewport3D::gizmoScale() const { return distance_ * 0.16; }

Aabb Viewport3D::currentSelectionBounds() const {
    Aabb box;
    for (const RenderItem& item : items_)
        if (doc_->selection().count(item.topId) && !item.groupedHole) box.merge(item.bounds);
    return box;
}

void Viewport3D::drawGizmo() {
    const Aabb box = currentSelectionBounds();
    if (!box.valid() || doc_->selection().empty() || alignMode_) return;
    const double len = gizmoScale();
    const Vec3 origin = box.center();
    const Vec3 dirs[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const QColor cols[3] = {QColor(0xe5, 0x53, 0x4b), QColor(0x5b, 0xb9, 0x74), QColor(0x2f, 0x86, 0xd6)};
    glClear(GL_DEPTH_BUFFER_BIT);
    auto& prog = *meshProgram_;
    prog.bind();
    prog.setUniformValue("uView", cachedView_);
    prog.setUniformValue("uProj", cachedProj_);
    prog.setUniformValue("uUnlit", 1);
    prog.setUniformValue("uClipCount", 0);
    prog.setUniformValue("uSolidKind", -1);
    for (int a = 0; a < 3; ++a) {
        Mat3 rot = Mat3::identity();
        if (a == 0) rot = Mat3::rotationY(kPi / 2);
        if (a == 1) rot = Mat3::rotationX(-kPi / 2);
        QColor c = (hoverGizmo_ == a || activeAxis_ == a) ? QColor(0xff, 0xb7, 0x1b) : cols[a];
        prog.setUniformValue("uColor", QVector4D(float(c.redF()), float(c.greenF()), float(c.blueF()), 1.f));
        RenderItem shaft;
        shaft.mesh = scene::meshFor(PrimitiveKind::Cylinder, {len * 0.025, len * 0.72, 0, 0});
        shaft.world = {rot, origin};
        drawItem(shaft, false, -1, nullptr);
        RenderItem head;
        head.mesh = scene::meshFor(PrimitiveKind::Cone, {len * 0.075, 0, len * 0.26, 0});
        head.world = {rot, origin + dirs[a] * (len * 0.72)};
        drawItem(head, false, -1, nullptr);
    }
    glFrontFace(GL_CCW);
    prog.release();
}

std::vector<std::pair<Vec3, int>> Viewport3D::alignDots(std::vector<AlignEdge>* edges) const {
    std::vector<std::pair<Vec3, int>> dots;
    if (doc_->selection().size() < 2) return dots;
    const Aabb box = currentSelectionBounds();
    if (!box.valid()) return dots;
    const Vec3 c = box.center();
    const Vec3 e = eye();
    const double pad = std::max({box.size().x, box.size().y, box.size().z}) * 0.08 + 0.3;
    const double nearX = e.x < c.x ? box.lo.x - pad : box.hi.x + pad;
    const double nearY = e.y < c.y ? box.lo.y - pad : box.hi.y + pad;
    const double farX = e.x < c.x ? box.hi.x + pad : box.lo.x - pad;
    const double farY = e.y < c.y ? box.hi.y + pad : box.lo.y - pad;
    const double lowZ = box.lo.z - pad;
    const AlignEdge order[3] = {AlignEdge::Min, AlignEdge::Center, AlignEdge::Max};
    for (int i = 0; i < 3; ++i) {
        const double x = i == 0 ? box.lo.x : (i == 1 ? c.x : box.hi.x);
        const double y = i == 0 ? box.lo.y : (i == 1 ? c.y : box.hi.y);
        const double z = i == 0 ? box.lo.z : (i == 1 ? c.z : box.hi.z);
        dots.push_back({{x, nearY, lowZ}, 0});
        dots.push_back({{nearX, y, lowZ}, 1});
        dots.push_back({{farX, farY, z}, 2});
        if (edges) {
            edges->push_back(order[i]);
            edges->push_back(order[i]);
            edges->push_back(order[i]);
        }
    }
    return dots;
}

int Viewport3D::hitAlignDot(const QPointF& pos, int* axis, AlignEdge* edge) const {
    if (!alignMode_) return -1;
    std::vector<AlignEdge> edges;
    const auto dots = alignDots(&edges);
    for (std::size_t i = 0; i < dots.size(); ++i) {
        bool vis = false;
        const QPointF s = project(dots[i].first, &vis);
        if (vis && QLineF(s, pos).length() < 10.0) {
            *axis = dots[i].second;
            *edge = edges[i];
            return int(i);
        }
    }
    return -1;
}

int Viewport3D::hitGizmo(const QPointF& pos) const {
    const Aabb box = currentSelectionBounds();
    if (!box.valid() || doc_->selection().empty() || alignMode_) return -1;
    const double len = gizmoScale();
    const Vec3 o = box.center();
    const Vec3 dirs[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int best = -1;
    double bestDist = 9.0;
    for (int a = 0; a < 3; ++a) {
        bool v0 = false, v1 = false;
        const QPointF p0 = project(o, &v0);
        const QPointF p1 = project(o + dirs[a] * (len * 0.98), &v1);
        if (!v0 || !v1) continue;
        const QPointF d = p1 - p0;
        const double l2 = d.x() * d.x() + d.y() * d.y();
        double t = l2 > 0 ? ((pos.x() - p0.x()) * d.x() + (pos.y() - p0.y()) * d.y()) / l2 : 0.0;
        t = std::clamp(t, 0.0, 1.0);
        const double dist = QLineF(pos, p0 + d * t).length();
        if (dist < bestDist) {
            bestDist = dist;
            best = a;
        }
    }
    return best;
}

void Viewport3D::paintGL() {
    buildItems();
    cachedView_ = viewMatrix();
    cachedProj_ = projectionMatrix();
    glClearColor(0.1f, 0.11f, 0.13f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    drawBackground();
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    drawGrid();

    auto& prog = *meshProgram_;
    prog.bind();
    prog.setUniformValue("uView", cachedView_);
    prog.setUniformValue("uProj", cachedProj_);
    const auto& sel = doc_->selection();
    const QColor accent = theme::palette().accent;
    auto tinted = [&](const RenderItem& item) {
        QColor c = item.color;
        if (item.source) c = mix(c, QColor(0xff, 0xb7, 0x1b), item.marker ? 0.0 : 0.4);
        if (sel.count(item.topId)) c = mix(c, accent, 0.42);
        else if (item.topId == hoverTop_) c = mix(c, Qt::white, 0.16);
        return c;
    };
    auto setColor = [&](const QColor& c, float alpha) {
        prog.setUniformValue("uColor", QVector4D(float(c.redF()), float(c.greenF()), float(c.blueF()), alpha));
    };

    prog.setUniformValue("uUnlit", 0);
    for (const RenderItem& item : items_) {
        if (item.hole || item.marker) continue;
        if (item.kind == PrimitiveKind::Mesh) {
            RenderItem whole = item;
            whole.cutters.clear();
            setColor(tinted(item), 1.f);
            drawItem(whole, false, -1, nullptr);
            continue;
        }
        setColor(tinted(item), 1.f);
        drawItem(item, false, -1, nullptr);
    }
    for (const RenderItem& solid : items_) {
        if (solid.hole || solid.marker || solid.cutters.empty() || solid.kind == PrimitiveKind::Mesh) continue;
        setColor(tinted(solid), 1.f);
        for (std::size_t j = 0; j < solid.cutters.size() && j < std::size_t(kMaxClip); ++j) {
            const RenderItem& hole = items_[std::size_t(solid.cutters[j])];
            drawItem(hole, true, int(j), &solid);
        }
    }
    prog.setUniformValue("uUnlit", 1);
    for (const RenderItem& item : items_) {
        if (!item.marker) continue;
        QColor c = tinted(item);
        setColor(c, 1.f);
        drawItem(item, false, -1, nullptr);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    prog.setUniformValue("uUnlit", 0);
    for (const RenderItem& item : items_) {
        if (!item.hole || item.groupedHole) continue;
        QColor c = sel.count(item.topId) ? mix(QColor(0xe5, 0x53, 0x4b), accent, 0.45) : QColor(0xe5, 0x53, 0x4b);
        setColor(c, 0.42f);
        drawItem(item, false, -1, nullptr);
        glCullFace(GL_FRONT);
        setColor(c, 0.22f);
        drawItem(item, false, -1, nullptr);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glFrontFace(GL_CCW);
    glCullFace(GL_BACK);
    prog.release();

    glDisable(GL_CULL_FACE);
    const Aabb selBox = currentSelectionBounds();
    if (!sel.empty()) drawSelectionBox(selBox);
    glEnable(GL_CULL_FACE);
    drawGizmo();
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    if (overlay_) overlay_->update();
}

void Viewport3D::resizeEvent(QResizeEvent* e) {
    QOpenGLWidget::resizeEvent(e);
    if (overlay_) overlay_->setGeometry(rect());
}

void Viewport3D::paintOverlay(QPainter& p) {
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const auto& pal = theme::palette();

    const QPointF origin(54, height() - 54);
    const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const QColor cols[3] = {QColor(0xe5, 0x53, 0x4b), QColor(0x5b, 0xb9, 0x74), QColor(0x2f, 0x86, 0xd6)};
    const char* names[3] = {"X", "Y", "Z"};
    struct Proj { double depth; int idx; QPointF d; };
    std::vector<Proj> order;
    for (int i = 0; i < 3; ++i) {
        const QVector4D v = cachedView_ * QVector4D(float(axes[i].x), float(axes[i].y), float(axes[i].z), 0.f);
        order.push_back({double(v.z()), i, QPointF(v.x(), -v.y()) * 34.0});
    }
    std::sort(order.begin(), order.end(), [](const Proj& a, const Proj& b) { return a.depth < b.depth; });
    p.setBrush(QColor(0, 0, 0, 50));
    p.setPen(Qt::NoPen);
    p.drawEllipse(origin, 44, 44);
    QFont f = font();
    f.setBold(true);
    f.setPointSizeF(8.5);
    p.setFont(f);
    for (const Proj& pr : order) {
        p.setPen(QPen(cols[pr.idx], 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(origin, origin + pr.d);
        p.setBrush(cols[pr.idx]);
        p.setPen(Qt::NoPen);
        p.drawEllipse(origin + pr.d, 8, 8);
        p.setPen(QColor(0x23, 0x23, 0x23));
        p.drawText(QRectF(origin.x() + pr.d.x() - 8, origin.y() + pr.d.y() - 8, 16, 16), Qt::AlignCenter, names[pr.idx]);
    }

    const Aabb box = currentSelectionBounds();
    if (box.valid() && !doc_->selection().empty()) {
        bool vis = false;
        const QPointF s = project({box.center().x, box.center().y, box.hi.z}, &vis);
        if (vis) {
            const Vec3 sz = box.size();
            const QString text = QStringLiteral("%1 × %2 × %3 %4").arg(LengthUnits::instance().show(sz.x), 0, 'g', 4).arg(LengthUnits::instance().show(sz.y), 0, 'g', 4).arg(LengthUnits::instance().show(sz.z), 0, 'g', 4).arg(LengthUnits::instance().symbol());
            p.setFont(font());
            const double labelWidth = std::max(140.0, double(fontMetrics().horizontalAdvance(text) + 24));
            const QRectF r(s.x() - labelWidth / 2, s.y() - 34, labelWidth, 20);
            p.setBrush(QColor(0x23, 0x23, 0x23, 200));
            p.setPen(QPen(pal.accent, 1));
            p.drawRoundedRect(r, 5, 5);
            p.setPen(pal.text);
            p.drawText(r, Qt::AlignCenter, text);
        }
    }

    if (alignMode_) {
        std::vector<AlignEdge> edges;
        const auto dots = alignDots(&edges);
        const QPointF mouse = mapFromGlobal(QCursor::pos());
        for (std::size_t i = 0; i < dots.size(); ++i) {
            bool vis = false;
            const QPointF s = project(dots[i].first, &vis);
            if (!vis) continue;
            const bool hot = QLineF(s, mouse).length() < 10.0;
            p.setBrush(hot ? QColor(0xff, 0xb7, 0x1b) : QColor(0xff, 0xff, 0xff));
            p.setPen(QPen(cols[dots[i].second], 2.5));
            p.drawEllipse(s, hot ? 7.0 : 5.0, hot ? 7.0 : 5.0);
        }
        const QString msg = doc_->selection().size() < 2 ? QStringLiteral("Select two or more shapes to align")
                                                          : QStringLiteral("Select a marker to align the selected shapes to that position");
        QRectF r(0, 12, width(), 24);
        p.setPen(pal.text);
        p.drawText(r, Qt::AlignHCenter | Qt::AlignVCenter, msg);
    }

    if (width() > 780 && !alignMode_) {
        p.setFont(font());
        p.setPen(QColor(pal.textMuted.red(), pal.textMuted.green(), pal.textMuted.blue(), 170));
        p.drawText(QRectF(0, height() - 34, width() - 16, 22), Qt::AlignRight | Qt::AlignVCenter,
                   QStringLiteral("Drag: orbit  ·  Wheel: zoom  ·  Shift + drag: pan  ·  Drag a shape: move"));
    }

    if (drag_ == Drag::Rubber) {
        p.setBrush(QColor(pal.accent.red(), pal.accent.green(), pal.accent.blue(), 40));
        p.setPen(QPen(pal.accent, 1));
        p.drawRect(rubber_.normalized());
    }
}

QImage Viewport3D::renderImage() { return grabFramebuffer(); }

Vec3 Viewport3D::viewCenterOnGround() const {
    return {std::round(target_.x / snap_) * snap_, std::round(target_.y / snap_) * snap_, 0.0};
}

}
