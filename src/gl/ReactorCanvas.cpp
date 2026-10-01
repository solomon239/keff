#include "gl/ReactorCanvas.h"

#include <QMatrix4x4>
#include <QSurfaceFormat>
#include <algorithm>
#include <cmath>

namespace keff {

namespace {

constexpr unsigned kCapVertexCapacity = 512;
constexpr int kMaterialSlots = 48;
constexpr float kMaskScale = 1.5f;

const char* kVertex = R"(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aMat;
uniform mat4 uMvp;
uniform mat3 uViewRot;
uniform float uZScale;
uniform vec3 uOffset;
out vec3 vWorld;
out vec3 vNormalView;
flat out float vMat;
void main() {
    vec3 w = aPos + uOffset;
    vWorld = w;
    vNormalView = uViewRot * vec3(aNormal.xy, aNormal.z / uZScale);
    vMat = aMat;
    gl_Position = uMvp * vec4(w, 1.0);
}
)";

const char* kFragment = R"(#version 330 core
in vec3 vWorld;
in vec3 vNormalView;
flat in float vMat;
uniform vec4 uMatData[192];
uniform float uSelected;
uniform float uHover;
uniform float uPower;
uniform float uAlphaScale;
uniform vec2 uCutDir;
uniform float uCutCos;
uniform int uCutaway;
uniform int uPass;
uniform float uMaskPart;
out vec4 fragColor;
const vec3 L = vec3(-0.35, 0.55, 0.75) * 0.8472;
const vec3 H = vec3(-0.1807, 0.2840, 0.9418);
void main() {
    int mi = int(vMat + 0.5) * 4;
    vec4 d0 = uMatData[mi];
    vec4 d1 = uMatData[mi + 1];
    vec4 d2 = uMatData[mi + 2];
    vec4 d3 = uMatData[mi + 3];
    if (uCutaway != 0 && d2.z > 0.5 && vWorld.z < d2.w) {
        float r = length(vWorld.xy);
        if (r > 1e-4 && dot(vWorld.xy, uCutDir) > uCutCos * r) discard;
    }
    if (uPass >= 2) {
        float s = abs(d3.x - uSelected) < 0.5 ? 1.0 : 0.0;
        float h = abs(d3.x - uHover) < 0.5 ? 1.0 : 0.0;
        if (uPass == 3 && s + h < 0.5) discard;
        fragColor = vec4(s, h, 0.0, 1.0);
        return;
    }
    vec3 n = normalize(vNormalView);
    if (n.z < 0.0) n = -n;
    float diff = max(dot(n, L), 0.0);
    float sp = max(dot(n, H), 0.0);
    float s2 = sp * sp;
    float s4 = s2 * s2;
    float s8 = s4 * s4;
    float s16 = s8 * s8;
    float spec = s16 * s8 * s4 * s2 * d2.x;
    float rimBase = 1.0 - min(1.0, n.z);
    float rim = rimBase * rimBase * rimBase * 0.14;
    vec3 col = d0.rgb * (0.36 + 0.64 * diff) + vec3(spec + rim * 0.5, spec + rim * 0.65, spec + rim * 0.9);
    col += d1.rgb * (d1.a + d2.y * uPower);
    if (abs(d3.x - uSelected) < 0.5) col = col * 0.88 + vec3(0.14, 0.10, 0.01);
    else if (abs(d3.x - uHover) < 0.5) col += vec3(0.08);
    float a = d0.a;
    if (uPass == 1) a = min(0.75, a * (d2.y > 0.0 ? uAlphaScale : 1.0));
    fragColor = vec4(col, a);
}
)";

const char* kOutlineFragment = R"(#version 330 core
uniform sampler2D uMask;
uniform vec2 uViewport;
uniform vec2 uTexel;
uniform float uRadius;
out vec4 fragColor;
void main() {
    vec2 uv = gl_FragCoord.xy / uViewport;
    vec2 c = texture(uMask, uv).rg;
    vec2 mn = c;
    for (int i = 0; i < 8; ++i) {
        float a = 0.785398 * float(i);
        mn = min(mn, texture(uMask, uv + vec2(cos(a), sin(a)) * uRadius * uTexel).rg);
    }
    vec2 inside = smoothstep(vec2(0.35), vec2(0.65), c);
    vec2 edge = inside * (1.0 - smoothstep(vec2(0.35), vec2(0.65), mn));
    float aS = max(edge.x * 0.95, inside.x * 0.12);
    float aH = max(edge.y * 0.95, inside.y * 0.12);
    float a = max(aS, aH);
    if (a <= 0.003) discard;
    vec3 col = aS >= aH ? vec3(1.0, 0.72, 0.10) : vec3(1.0);
    fragColor = vec4(col, a);
}
)";

const char* kBgVertex = R"(#version 330 core
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(p * 2.0 - 1.0, 0.999, 1.0);
}
)";

const char* kBgFragment = R"(#version 330 core
uniform vec3 uTop;
uniform vec3 uBottom;
uniform float uHeight;
out vec4 fragColor;
void main() {
    float t = clamp(1.0 - gl_FragCoord.y / uHeight, 0.0, 1.0);
    fragColor = vec4(mix(uTop, uBottom, t), 1.0);
}
)";

void enableVertexLayout(QOpenGLFunctions_3_3_Core* f) {
    f->glEnableVertexAttribArray(0);
    f->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(0));
    f->glEnableVertexAttribArray(1);
    f->glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    f->glEnableVertexAttribArray(2);
    f->glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float), reinterpret_cast<void*>(6 * sizeof(float)));
}

}

ReactorCanvas::ReactorCanvas(const ReactorScene* scene, QWidget* parent) : QOpenGLWidget(parent), scene_(scene) {
    QSurfaceFormat fmt;
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    fmt.setDepthBufferSize(24);
    fmt.setSamples(4);
    fmt.setSwapInterval(1);
    setFormat(fmt);
    setAttribute(Qt::WA_TransparentForMouseEvents);
}

ReactorCanvas::~ReactorCanvas() {
    makeCurrent();
    releaseGpu();
    doneCurrent();
}

void ReactorCanvas::setState(const CanvasState& state) {
    state_ = state;
    update();
}

void ReactorCanvas::releaseGpu() {
    if (!ready_) return;
    glDeleteBuffers(1, &staticVbo_);
    glDeleteBuffers(1, &staticEbo_);
    glDeleteBuffers(1, &transVbo_);
    glDeleteBuffers(1, &transEbo_);
    glDeleteVertexArrays(1, &staticVao_);
    glDeleteVertexArrays(1, &transVao_);
    glDeleteVertexArrays(1, &backgroundVao_);
    maskFbo_.reset();
    ready_ = false;
}

void ReactorCanvas::uploadStatic() {
    std::vector<float> vertices;
    std::vector<uint32_t> indices;
    draws_.clear();
    const auto& meshes = scene_->opaque();
    for (size_t m = 0; m < meshes.size(); ++m) {
        const RasterMesh& mesh = meshes[m];
        const uint32_t base = static_cast<uint32_t>(vertices.size() / 7);
        for (const RasterVertex& v : mesh.vertices)
            vertices.insert(vertices.end(), {v.position.x(), v.position.y(), v.position.z(), v.normal.x(), v.normal.y(), v.normal.z(), static_cast<float>(mesh.material)});
        Draw d;
        d.firstIndex = static_cast<unsigned>(indices.size());
        d.count = static_cast<unsigned>(mesh.indices.size());
        d.mesh = static_cast<int>(m);
        for (uint32_t i : mesh.indices) indices.push_back(base + i);
        draws_.push_back(d);
    }
    glGenVertexArrays(1, &staticVao_);
    glGenBuffers(1, &staticVbo_);
    glGenBuffers(1, &staticEbo_);
    glBindVertexArray(staticVao_);
    glBindBuffer(GL_ARRAY_BUFFER, staticVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, staticEbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size() * sizeof(uint32_t)), indices.data(), GL_STATIC_DRAW);
    enableVertexLayout(this);

    std::vector<float> glass;
    transCentroids_.clear();
    transTriangles_.clear();
    for (const RasterMesh& mesh : scene_->translucent()) {
        const uint32_t base = static_cast<uint32_t>(glass.size() / 7);
        for (const RasterVertex& v : mesh.vertices)
            glass.insert(glass.end(), {v.position.x(), v.position.y(), v.position.z(), v.normal.x(), v.normal.y(), v.normal.z(), static_cast<float>(mesh.material)});
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const uint32_t a = base + mesh.indices[i], b = base + mesh.indices[i + 1], c = base + mesh.indices[i + 2];
            transTriangles_.insert(transTriangles_.end(), {a, b, c});
            transCentroids_.push_back((mesh.vertices[mesh.indices[i]].position + mesh.vertices[mesh.indices[i + 1]].position + mesh.vertices[mesh.indices[i + 2]].position) / 3.0f);
        }
    }
    transStaticVertices_ = static_cast<unsigned>(glass.size() / 7);
    glGenVertexArrays(1, &transVao_);
    glGenBuffers(1, &transVbo_);
    glGenBuffers(1, &transEbo_);
    glBindVertexArray(transVao_);
    glBindBuffer(GL_ARRAY_BUFFER, transVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>((transStaticVertices_ + kCapVertexCapacity) * 7 * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(glass.size() * sizeof(float)), glass.data());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, transEbo_);
    enableVertexLayout(this);
    glBindVertexArray(0);
    glGenVertexArrays(1, &backgroundVao_);

    materialData_.clear();
    for (const RasterMaterial& m : scene_->materials()) {
        materialData_.insert(materialData_.end(), {static_cast<float>(m.base.redF()), static_cast<float>(m.base.greenF()), static_cast<float>(m.base.blueF()), m.alpha});
        materialData_.insert(materialData_.end(), {static_cast<float>(m.emissive.redF()), static_cast<float>(m.emissive.greenF()), static_cast<float>(m.emissive.blueF()), m.emissiveBase});
        materialData_.insert(materialData_.end(), {m.specular, m.emissivePower, m.cutaway ? 1.0f : 0.0f, std::min(m.cutTop, 1.0e6f)});
        materialData_.insert(materialData_.end(), {static_cast<float>(m.part), 0.0f, 0.0f, 0.0f});
    }
    materialData_.resize(static_cast<size_t>(kMaterialSlots) * 16, 0.0f);
    keys_.reserve(transCentroids_.size() + 256);
    sortedIndices_.reserve((transCentroids_.size() + 256) * 3);
}

void ReactorCanvas::initializeGL() {
    initializeOpenGLFunctions();
    program_ = std::make_unique<QOpenGLShaderProgram>();
    background_ = std::make_unique<QOpenGLShaderProgram>();
    outlineProgram_ = std::make_unique<QOpenGLShaderProgram>();
    bool ok = program_->addShaderFromSourceCode(QOpenGLShader::Vertex, kVertex);
    ok = ok && program_->addShaderFromSourceCode(QOpenGLShader::Fragment, kFragment);
    ok = ok && program_->link();
    ok = ok && background_->addShaderFromSourceCode(QOpenGLShader::Vertex, kBgVertex);
    ok = ok && background_->addShaderFromSourceCode(QOpenGLShader::Fragment, kBgFragment);
    ok = ok && background_->link();
    ok = ok && outlineProgram_->addShaderFromSourceCode(QOpenGLShader::Vertex, kBgVertex);
    ok = ok && outlineProgram_->addShaderFromSourceCode(QOpenGLShader::Fragment, kOutlineFragment);
    ok = ok && outlineProgram_->link();
    if (!ok) {
        failed_ = true;
        emit initialisationFailed();
        return;
    }
    uploadStatic();
    loc_.mvp = program_->uniformLocation("uMvp");
    loc_.viewRot = program_->uniformLocation("uViewRot");
    loc_.zScale = program_->uniformLocation("uZScale");
    loc_.offset = program_->uniformLocation("uOffset");
    loc_.selected = program_->uniformLocation("uSelected");
    loc_.hover = program_->uniformLocation("uHover");
    loc_.power = program_->uniformLocation("uPower");
    loc_.alphaScale = program_->uniformLocation("uAlphaScale");
    loc_.cutDir = program_->uniformLocation("uCutDir");
    loc_.cutCos = program_->uniformLocation("uCutCos");
    loc_.cutaway = program_->uniformLocation("uCutaway");
    loc_.pass = program_->uniformLocation("uPass");
    loc_.maskPart = program_->uniformLocation("uMaskPart");
    loc_.matData = program_->uniformLocation("uMatData");
    program_->bind();
    program_->setUniformValueArray(loc_.matData, reinterpret_cast<const QVector4D*>(materialData_.data()), 192);
    program_->setUniformValue(loc_.cutDir, QVector2D(ReactorScene::cutawayDirX(), ReactorScene::cutawayDirY()));
    program_->setUniformValue(loc_.cutCos, std::cos(ReactorScene::cutawayHalfAngle()));
    program_->release();
    ready_ = true;
}

void ReactorCanvas::drawOpaque(int pass) {
    program_->setUniformValue(loc_.pass, pass);
    glBindVertexArray(staticVao_);
    const auto& meshes = scene_->opaque();
    unsigned runFirst = 0, runCount = 0;
    QVector3D runOffset;
    bool have = false;
    auto flush = [&] {
        if (!have || runCount == 0) return;
        program_->setUniformValue(loc_.offset, runOffset);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(runCount), GL_UNSIGNED_INT, reinterpret_cast<void*>(static_cast<uintptr_t>(runFirst) * sizeof(uint32_t)));
        have = false;
        runCount = 0;
    };
    for (const Draw& d : draws_) {
        const QVector3D off = meshes[static_cast<size_t>(d.mesh)].offset;
        if (have && off == runOffset && d.firstIndex == runFirst + runCount) {
            runCount += d.count;
            continue;
        }
        flush();
        have = true;
        runFirst = d.firstIndex;
        runCount = d.count;
        runOffset = off;
    }
    flush();
    glBindVertexArray(0);
}

void ReactorCanvas::drawOutlines(int vw, int vh, const QMatrix4x4&) {
    const int mw = std::min(static_cast<int>(vw * kMaskScale), 3072), mh = std::min(static_cast<int>(vh * kMaskScale), 3072);
    if (!maskFbo_ || maskFbo_->width() != mw || maskFbo_->height() != mh) {
        maskFbo_ = std::make_unique<QOpenGLFramebufferObject>(QSize(mw, mh), QOpenGLFramebufferObject::Depth);
        glBindTexture(GL_TEXTURE_2D, maskFbo_->texture());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    maskFbo_->bind();
    glViewport(0, 0, mw, mh);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    program_->bind();
    program_->setUniformValue(loc_.selected, static_cast<float>(state_.selected));
    program_->setUniformValue(loc_.hover, static_cast<float>(state_.hover == state_.selected ? -1 : state_.hover));
    drawOpaque(2);
    glDepthMask(GL_FALSE);
    program_->setUniformValue(loc_.pass, 3);
    program_->setUniformValue(loc_.offset, QVector3D(0, 0, 0));
    glBindVertexArray(transVao_);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(transIndexCount_), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    program_->release();

    glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    glViewport(0, 0, vw, vh);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    outlineProgram_->bind();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, maskFbo_->texture());
    outlineProgram_->setUniformValue("uMask", 0);
    outlineProgram_->setUniformValue("uViewport", QVector2D(static_cast<float>(vw), static_cast<float>(vh)));
    outlineProgram_->setUniformValue("uTexel", QVector2D(1.0f / mw, 1.0f / mh));
    outlineProgram_->setUniformValue("uRadius", 1.6f * kMaskScale);
    glBindVertexArray(backgroundVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    outlineProgram_->release();
    glDisable(GL_BLEND);
}

void ReactorCanvas::paintGL() {
    if (!ready_) return;
    const qreal dpr = devicePixelRatioF();
    const int vw = std::max(1, static_cast<int>(width() * dpr));
    const int vh = std::max(1, static_cast<int>(height() * dpr));
    glViewport(0, 0, vw, vh);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glDisable(GL_DEPTH_TEST);
    background_->bind();
    background_->setUniformValue("uTop", QVector3D(state_.top.redF(), state_.top.greenF(), state_.top.blueF()));
    background_->setUniformValue("uBottom", QVector3D(state_.bottom.redF(), state_.bottom.greenF(), state_.bottom.blueF()));
    background_->setUniformValue("uHeight", static_cast<float>(vh));
    glBindVertexArray(backgroundVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    background_->release();

    const OrbitCamera& cam = state_.camera;
    const ViewBasis basis = makeViewBasis(cam);
    QMatrix4x4 view;
    view.lookAt(basis.eye, basis.eye + basis.forward, QVector3D(0, 0, 1));
    QMatrix4x4 proj;
    proj.perspective(cam.fovY * 180.0f / 3.14159265f, static_cast<float>(vw) / vh, 1.0f, 400.0f);
    QMatrix4x4 model;
    model.scale(1.0f, 1.0f, cam.zScale);
    const QMatrix4x4 mvp = proj * view * model;

    program_->bind();
    program_->setUniformValue(loc_.mvp, mvp);
    program_->setUniformValue(loc_.viewRot, view.normalMatrix());
    program_->setUniformValue(loc_.zScale, cam.zScale);
    program_->setUniformValue(loc_.selected, static_cast<float>(state_.selected));
    program_->setUniformValue(loc_.hover, static_cast<float>(state_.hover));
    program_->setUniformValue(loc_.power, state_.power);
    program_->setUniformValue(loc_.alphaScale, 1.0f + 1.4f * state_.power);
    program_->setUniformValue(loc_.cutaway, state_.cutaway ? 1 : 0);
    program_->setUniformValue(loc_.maskPart, -1.0f);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    drawOpaque(0);

    capVertices_.clear();
    std::vector<uint32_t> capTriangles;
    std::vector<QVector3D> capCentroids;
    if (state_.cutaway) {
        for (const RasterMesh& cap : buildWaterCaps(*scene_, cam)) {
            const uint32_t base = transStaticVertices_ + static_cast<uint32_t>(capVertices_.size() / 7);
            if (capVertices_.size() / 7 + cap.vertices.size() > kCapVertexCapacity) break;
            for (const RasterVertex& v : cap.vertices)
                capVertices_.insert(capVertices_.end(), {v.position.x(), v.position.y(), v.position.z(), v.normal.x(), v.normal.y(), v.normal.z(), static_cast<float>(cap.material)});
            for (size_t i = 0; i + 2 < cap.indices.size(); i += 3) {
                capTriangles.insert(capTriangles.end(), {base + cap.indices[i], base + cap.indices[i + 1], base + cap.indices[i + 2]});
                capCentroids.push_back((cap.vertices[cap.indices[i]].position + cap.vertices[cap.indices[i + 1]].position + cap.vertices[cap.indices[i + 2]].position) / 3.0f);
            }
        }
    }
    const size_t staticTris = transCentroids_.size();
    keys_.clear();
    const float zs = cam.zScale;
    for (size_t i = 0; i < staticTris; ++i) {
        const QVector3D& c = transCentroids_[i];
        const float depth = (c.x() - basis.eye.x()) * basis.forward.x() + (c.y() - basis.eye.y()) * basis.forward.y() + (c.z() * zs - basis.eye.z()) * basis.forward.z();
        keys_.push_back({depth, static_cast<uint32_t>(i)});
    }
    for (size_t i = 0; i < capCentroids.size(); ++i) {
        const QVector3D& c = capCentroids[i];
        const float depth = (c.x() - basis.eye.x()) * basis.forward.x() + (c.y() - basis.eye.y()) * basis.forward.y() + (c.z() * zs - basis.eye.z()) * basis.forward.z();
        keys_.push_back({depth, static_cast<uint32_t>(staticTris + i)});
    }
    std::sort(keys_.begin(), keys_.end(), [](const SortKey& a, const SortKey& b) { return a.depth > b.depth; });
    sortedIndices_.clear();
    for (const SortKey& k : keys_) {
        const uint32_t* t = k.first < staticTris ? &transTriangles_[static_cast<size_t>(k.first) * 3] : &capTriangles[static_cast<size_t>(k.first - staticTris) * 3];
        sortedIndices_.insert(sortedIndices_.end(), {t[0], t[1], t[2]});
    }
    transIndexCount_ = static_cast<unsigned>(sortedIndices_.size());

    glBindVertexArray(transVao_);
    glBindBuffer(GL_ARRAY_BUFFER, transVbo_);
    if (!capVertices_.empty())
        glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(transStaticVertices_) * 7 * sizeof(float), static_cast<GLsizeiptr>(capVertices_.size() * sizeof(float)), capVertices_.data());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, transEbo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(sortedIndices_.size() * sizeof(uint32_t)), sortedIndices_.data(), GL_STREAM_DRAW);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    program_->setUniformValue(loc_.pass, 1);
    program_->setUniformValue(loc_.offset, QVector3D(0, 0, 0));
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(transIndexCount_), GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    program_->release();

    if (state_.selected >= 0 || state_.hover >= 0) drawOutlines(vw, vh, mvp);
}

}
