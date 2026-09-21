#include "app/CutawayView.h"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "app/PlotWidget.h"
#include "app/LengthUnits.h"
#include "app/Theme.h"

namespace keff {

namespace {

const char* kVertexShader = R"(#version 330 core
out vec2 ndc;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    ndc = p * 2.0 - 1.0;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

const char* kFragmentShader = R"(#version 330 core
in vec2 ndc;
out vec4 color;
uniform mat4 invViewProj;
uniform vec3 boxLo;
uniform vec3 boxHi;
uniform ivec3 dims;
uniform sampler3D vol;
uniform float rangeLow;
uniform float rangeHigh;
uniform int logScale;
uniform int clipAxis;
uniform float clipPos;
uniform float clipSide;

vec3 jet(float v) {
    v = clamp(v, 0.0, 1.0);
    return clamp(vec3(1.5) - abs(vec3(4.0 * v - 3.0, 4.0 * v - 2.0, 4.0 * v - 1.0)), 0.0, 1.0);
}

void main() {
    vec4 nearP = invViewProj * vec4(ndc, -1.0, 1.0);
    vec4 farP = invViewProj * vec4(ndc, 1.0, 1.0);
    vec3 o = nearP.xyz / nearP.w;
    vec3 d = normalize(farP.xyz / farP.w - o);
    vec3 inv = 1.0 / d;
    vec3 t0 = (boxLo - o) * inv;
    vec3 t1 = (boxHi - o) * inv;
    vec3 tmn = min(t0, t1);
    vec3 tmx = max(t0, t1);
    float tmin = max(max(tmn.x, tmn.y), tmn.z);
    float tmax = min(min(tmx.x, tmx.y), tmx.z);
    vec3 entryNormal = vec3(0.0);
    if (tmin == tmn.x) entryNormal = vec3(-sign(d.x), 0.0, 0.0);
    else if (tmin == tmn.y) entryNormal = vec3(0.0, -sign(d.y), 0.0);
    else entryNormal = vec3(0.0, 0.0, -sign(d.z));
    if (clipAxis >= 0) {
        float da = d[clipAxis];
        float oa = o[clipAxis];
        float tp = (clipPos - oa) / da;
        float inside = clipSide * (oa - clipPos);
        if (abs(da) < 1e-9) {
            if (inside > 0.0) discard;
        } else if (clipSide * da > 0.0) {
            if (tp < tmax) tmax = tp;
        } else {
            if (tp > tmin) {
                tmin = tp;
                entryNormal = vec3(0.0);
                entryNormal[clipAxis] = clipSide;
            }
        }
    }
    if (tmax <= tmin) discard;
    vec3 size = boxHi - boxLo;
    vec3 cell = size / vec3(dims);
    float step = 0.35 * min(cell.x, min(cell.y, cell.z));
    int maxSteps = int(min((tmax - tmin) / step + 2.0, 4000.0));
    float t = tmin + 1e-4 * step;
    for (int i = 0; i < maxSteps; ++i) {
        if (t > tmax) break;
        vec3 p = o + d * t;
        vec3 local = (p - boxLo) / size * vec3(dims);
        ivec3 idx = clamp(ivec3(floor(local)), ivec3(0), dims - 1);
        float v = texelFetch(vol, idx, 0).r;
        if (v != 0.0) {
            float s;
            if (logScale == 1) s = (log(v) - log(rangeLow)) / max(1e-12, log(rangeHigh) - log(rangeLow));
            else s = (v - rangeLow) / max(1e-300, rangeHigh - rangeLow);
            vec3 n;
            if (i == 0) {
                n = entryNormal;
            } else {
                vec3 f = fract(local);
                vec3 lowD = f;
                vec3 highD = 1.0 - f;
                vec3 m = min(lowD, highD);
                if (m.x <= m.y && m.x <= m.z) n = vec3(lowD.x < highD.x ? -1.0 : 1.0, 0.0, 0.0);
                else if (m.y <= m.z) n = vec3(0.0, lowD.y < highD.y ? -1.0 : 1.0, 0.0);
                else n = vec3(0.0, 0.0, lowD.z < highD.z ? -1.0 : 1.0);
            }
            float light = 0.62 + 0.38 * max(dot(n, normalize(vec3(0.45, -0.55, 0.7))), 0.0) * 0.8 + 0.2 * abs(dot(n, -d));
            color = vec4(jet(s) * min(light, 1.0), 1.0);
            return;
        }
        t += step;
    }
    discard;
}
)";

QString legendNumber(double v) {
    if (v == 0.0) return QStringLiteral("0");
    const double a = std::abs(v);
    if (a >= 1e4 || a < 1e-2) return QString::number(v, 'e', 2);
    return QString::number(v, 'g', 4);
}

}

namespace {

class OverlayWidget : public QWidget {
public:
    OverlayWidget(CutawayView* owner) : QWidget(owner), owner_(owner) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setAttribute(Qt::WA_TranslucentBackground);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        owner_->paintOverlay(painter);
    }

private:
    CutawayView* owner_;
};

}

CutawayView::CutawayView(QWidget* parent) : QOpenGLWidget(parent) {
    setMinimumSize(260, 220);
    setFocusPolicy(Qt::StrongFocus);
    overlay_ = new OverlayWidget(this);
    overlay_->setGeometry(rect());
    overlay_->raise();
}

CutawayView::~CutawayView() {
    makeCurrent();
    if (glReady_) {
        if (texture_) glDeleteTextures(1, &texture_);
        if (vao_) glDeleteVertexArrays(1, &vao_);
    }
    doneCurrent();
}

void CutawayView::setVolume(const QVector<float>& values, int nx, int ny, int nz, const Vec3& lo, const Vec3& hi, double rangeLow, double rangeHigh, bool logScale,
                            const QString& units) {
    const bool newShape = nx != nx_ || ny != ny_ || nz != nz_ || lo.x != lo_.x || lo.y != lo_.y || lo.z != lo_.z || hi.x != hi_.x || hi.y != hi_.y || hi.z != hi_.z;
    pending_ = values;
    nx_ = nx;
    ny_ = ny;
    nz_ = nz;
    lo_ = lo;
    hi_ = hi;
    rangeLow_ = rangeLow;
    rangeHigh_ = rangeHigh;
    log_ = logScale;
    units_ = units;
    dirty_ = true;
    if (newShape) fitCamera();
    update();
}

void CutawayView::clearVolume() {
    nx_ = ny_ = nz_ = 0;
    pending_.clear();
    dirty_ = true;
    update();
}

void CutawayView::setCut(int axis, double position, bool keepUpper) {
    cutAxis_ = axis;
    cutPosition_ = position;
    keepUpper_ = keepUpper;
    update();
    if (overlay_) overlay_->update();
}

void CutawayView::fitCamera() {
    target_ = QVector3D(float(0.5 * (lo_.x + hi_.x)), float(0.5 * (lo_.y + hi_.y)), float(0.5 * (lo_.z + hi_.z)));
    const double dx = hi_.x - lo_.x, dy = hi_.y - lo_.y, dz = hi_.z - lo_.z;
    distance_ = 0.5 * std::sqrt(dx * dx + dy * dy + dz * dz) * 2.7;
    if (distance_ <= 0.0) distance_ = 100.0;
}

void CutawayView::setStandardView(const QString& name) {
    if (name == QLatin1String("Top")) {
        yaw_ = -kPi / 2;
        pitch_ = 1.5;
    } else if (name == QLatin1String("Front")) {
        yaw_ = -kPi / 2;
        pitch_ = 0.0;
    } else if (name == QLatin1String("Right")) {
        yaw_ = 0.0;
        pitch_ = 0.0;
    } else {
        yaw_ = -0.75;
        pitch_ = 0.5;
    }
    fitCamera();
    update();
}

void CutawayView::alignToCut() {
    if (cutAxis_ < 0) return;
    const bool fromUpper = !keepUpper_;
    if (cutAxis_ == 2) {
        yaw_ = -kPi / 2;
        pitch_ = fromUpper ? 1.5 : -1.5;
    } else if (cutAxis_ == 0) {
        yaw_ = fromUpper ? 0.0 : kPi;
        pitch_ = 0.0;
    } else {
        yaw_ = fromUpper ? kPi / 2 : -kPi / 2;
        pitch_ = 0.0;
    }
    update();
}

QVector3D CutawayView::cameraPosition() const {
    return target_ + QVector3D(float(std::cos(pitch_) * std::cos(yaw_)), float(std::cos(pitch_) * std::sin(yaw_)), float(std::sin(pitch_))) * float(distance_);
}

QMatrix4x4 CutawayView::viewMatrix() const {
    QMatrix4x4 v;
    v.lookAt(cameraPosition(), target_, QVector3D(0, 0, 1));
    return v;
}

QMatrix4x4 CutawayView::projectionMatrix() const {
    QMatrix4x4 p;
    const float aspect = height() > 0 ? float(width()) / float(height()) : 1.0f;
    p.perspective(35.0f, aspect, float(distance_ * 0.02), float(distance_ * 12.0));
    return p;
}

QPointF CutawayView::project(const QVector3D& p) const {
    const QVector4D c = projectionMatrix() * viewMatrix() * QVector4D(p, 1.0f);
    if (c.w() <= 1e-6f) return {-1e6, -1e6};
    return {(c.x() / c.w() * 0.5 + 0.5) * width(), (1.0 - (c.y() / c.w() * 0.5 + 0.5)) * height()};
}

void CutawayView::initializeGL() {
    initializeOpenGLFunctions();
    program_.addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    program_.addShaderFromSourceCode(QOpenGLShader::Fragment, kFragmentShader);
    program_.link();
    glGenVertexArrays(1, &vao_);
    glGenTextures(1, &texture_);
    glReady_ = true;
}

void CutawayView::resizeGL(int, int) {}

void CutawayView::uploadVolume() {
    glBindTexture(GL_TEXTURE_3D, texture_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (nx_ > 0 && pending_.size() == nx_ * ny_ * nz_) {
        glTexImage3D(GL_TEXTURE_3D, 0, GL_R32F, nx_, ny_, nz_, 0, GL_RED, GL_FLOAT, pending_.constData());
    } else {
        const float zero = 0.0f;
        glTexImage3D(GL_TEXTURE_3D, 0, GL_R32F, 1, 1, 1, 0, GL_RED, GL_FLOAT, &zero);
    }
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    dirty_ = false;
}

void CutawayView::paintGL() {
    const QColor bg(20, 24, 30);
    glClearColor(float(bg.redF()), float(bg.greenF()), float(bg.blueF()), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (dirty_) uploadVolume();
    if (nx_ > 0 && program_.isLinked()) {
        program_.bind();
        const QMatrix4x4 inv = (projectionMatrix() * viewMatrix()).inverted();
        program_.setUniformValue("invViewProj", inv);
        program_.setUniformValue("boxLo", QVector3D(float(lo_.x), float(lo_.y), float(lo_.z)));
        program_.setUniformValue("boxHi", QVector3D(float(hi_.x), float(hi_.y), float(hi_.z)));
        glUniform3i(program_.uniformLocation("dims"), nx_, ny_, nz_);
        program_.setUniformValue("rangeLow", float(rangeLow_));
        program_.setUniformValue("rangeHigh", float(rangeHigh_));
        program_.setUniformValue("logScale", log_ ? 1 : 0);
        program_.setUniformValue("clipAxis", cutAxis_);
        program_.setUniformValue("clipPos", float(cutPosition_));
        program_.setUniformValue("clipSide", keepUpper_ ? -1.0f : 1.0f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_3D, texture_);
        program_.setUniformValue("vol", 0);
        glBindVertexArray(vao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        program_.release();
    }
    if (overlay_) overlay_->update();
}

void CutawayView::paintOverlay(QPainter& painter) { drawOverlay(painter); }

void CutawayView::resizeEvent(QResizeEvent* e) {
    QOpenGLWidget::resizeEvent(e);
    if (overlay_) overlay_->setGeometry(rect());
}

void CutawayView::drawOverlay(QPainter& p) {
    const auto& pal = theme::palette();
    if (nx_ <= 0) {
        p.setPen(pal.textMuted);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("No data"));
        return;
    }
    const QVector3D a(float(lo_.x), float(lo_.y), float(lo_.z));
    const QVector3D b(float(hi_.x), float(hi_.y), float(hi_.z));
    auto corner = [&](int i) { return QVector3D((i & 1) ? b.x() : a.x(), (i & 2) ? b.y() : a.y(), (i & 4) ? b.z() : a.z()); };
    p.setPen(QPen(QColor(130, 130, 130, 150), 1));
    for (int i = 0; i < 8; ++i)
        for (int bit = 0; bit < 3; ++bit)
            if (!(i & (1 << bit))) p.drawLine(project(corner(i)), project(corner(i | (1 << bit))));
    drawOutlines(p);
    if (picked_.valid && picked_.ix < nx_ && picked_.iy < ny_ && picked_.iz < nz_) {
        const double cx = (hi_.x - lo_.x) / nx_, cy = (hi_.y - lo_.y) / ny_, cz = (hi_.z - lo_.z) / nz_;
        const QVector3D v0(float(lo_.x + picked_.ix * cx), float(lo_.y + picked_.iy * cy), float(lo_.z + picked_.iz * cz));
        auto vc = [&](int i) { return v0 + QVector3D((i & 1) ? float(cx) : 0.0f, (i & 2) ? float(cy) : 0.0f, (i & 4) ? float(cz) : 0.0f); };
        p.setPen(QPen(Qt::white, 2.0));
        for (int i = 0; i < 8; ++i)
            for (int bit = 0; bit < 3; ++bit)
                if (!(i & (1 << bit))) p.drawLine(project(vc(i)), project(vc(i | (1 << bit))));
    }
    if (cutAxis_ >= 0) {
        QVector3D c[4];
        const int u = cutAxis_ == 0 ? 1 : 0;
        const int v = cutAxis_ == 2 ? 1 : 2;
        const float lows[3] = {a.x(), a.y(), a.z()};
        const float highs[3] = {b.x(), b.y(), b.z()};
        for (int i = 0; i < 4; ++i) {
            float q[3];
            q[cutAxis_] = float(cutPosition_);
            q[u] = (i & 1) ? highs[u] : lows[u];
            q[v] = (i & 2) ? highs[v] : lows[v];
            c[i] = QVector3D(q[0], q[1], q[2]);
        }
        p.setPen(QPen(pal.accent, 1.5));
        p.drawLine(project(c[0]), project(c[1]));
        p.drawLine(project(c[1]), project(c[3]));
        p.drawLine(project(c[3]), project(c[2]));
        p.drawLine(project(c[2]), project(c[0]));
        const char names[3] = {'X', 'Y', 'Z'};
        p.setPen(pal.textMuted);
        p.drawText(QRectF(12, 8, width() - 140, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QStringLiteral("Cut at %1 = %2 %3, %4 side kept").arg(QChar(names[cutAxis_])).arg(LengthUnits::instance().show(cutPosition_), 0, 'f', 2).arg(LengthUnits::instance().symbol(), keepUpper_ ? QStringLiteral("upper") : QStringLiteral("lower")));
    }
    const QRectF bar(width() - 78, 40, 14, std::max(60, height() - 100));
    for (int i = 0; i < static_cast<int>(bar.height()); ++i) {
        const double t = 1.0 - static_cast<double>(i) / std::max(1.0, bar.height() - 1);
        p.fillRect(QRectF(bar.left(), bar.top() + i, bar.width(), 1.5), jetColor(t));
    }
    p.setPen(QPen(pal.border, 1));
    p.drawRect(bar);
    p.setPen(pal.textMuted);
    for (int i = 0; i < 5; ++i) {
        const double t = i / 4.0;
        const double v = log_ ? std::pow(10.0, std::log10(rangeLow_) + t * (std::log10(rangeHigh_) - std::log10(rangeLow_))) : rangeLow_ + t * (rangeHigh_ - rangeLow_);
        p.drawText(QRectF(bar.right() + 5, bar.bottom() - t * bar.height() - 8, 64, 16), Qt::AlignLeft | Qt::AlignVCenter, legendNumber(v));
    }
    p.drawText(QRectF(width() - 250, 12, 238, 22), Qt::AlignRight | Qt::AlignVCenter, units_.left(40));

    const QVector3D origin = target_ * 0.0f;
    Q_UNUSED(origin);
    const QPointF base(46, height() - 40);
    const QMatrix4x4 view = viewMatrix();
    const QColor colors[3] = {QColor(0xe5, 0x53, 0x4b), QColor(0x5b, 0xb9, 0x74), QColor(0x2f, 0x86, 0xd6)};
    const char names[3] = {'X', 'Y', 'Z'};
    for (int axis = 0; axis < 3; ++axis) {
        QVector3D dir(0, 0, 0);
        dir[axis] = 1.0f;
        const QVector3D cam = view.mapVector(dir);
        const QPointF end(base.x() + cam.x() * 30.0, base.y() - cam.y() * 30.0);
        p.setPen(QPen(colors[axis], 2));
        p.drawLine(base, end);
        p.drawText(QRectF(end.x() - 8 + cam.x() * 6, end.y() - 8 - cam.y() * 6, 16, 16), Qt::AlignCenter, QString(QChar(names[axis])));
    }
}

QImage CutawayView::renderImage() { return grab().toImage(); }

void CutawayView::mousePressEvent(QMouseEvent* e) {
    lastMouse_ = e->pos();
    pressPos_ = e->pos();
}

void CutawayView::mouseReleaseEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || (e->pos() - pressPos_).manhattanLength() > 3 || nx_ <= 0) return;
    const VoxelPick pick = pickVoxel(e->pos());
    setPickedVoxel(pick);
    if (pick.valid) emit voxelPicked(pick.ix, pick.iy, pick.iz);
    else emit pickCleared();
}

void CutawayView::setPickedVoxel(const VoxelPick& pick) {
    picked_ = pick;
    if (overlay_) overlay_->update();
}

void CutawayView::setOutlines(const std::vector<outline::Segment>& edges, const std::vector<outline::Segment>& section) {
    outlineEdges_ = edges;
    outlineSection_ = section;
    if (overlay_) overlay_->update();
}

void CutawayView::setOutlinesVisible(bool visible) {
    outlinesVisible_ = visible;
    if (overlay_) overlay_->update();
}

bool CutawayView::march(const QVector3D& o, const QVector3D& d, double limit, VoxelPick* hit) const {
    if (nx_ <= 0 || pending_.size() != nx_ * ny_ * nz_) return false;
    const double box_lo[3] = {lo_.x, lo_.y, lo_.z};
    const double box_hi[3] = {hi_.x, hi_.y, hi_.z};
    const double oo[3] = {o.x(), o.y(), o.z()};
    const double dd[3] = {d.x(), d.y(), d.z()};
    double tmin = -1e300, tmax = 1e300;
    for (int i = 0; i < 3; ++i) {
        const double inv = 1.0 / dd[i];
        const double t0 = (box_lo[i] - oo[i]) * inv;
        const double t1 = (box_hi[i] - oo[i]) * inv;
        tmin = std::max(tmin, std::min(t0, t1));
        tmax = std::min(tmax, std::max(t0, t1));
    }
    if (cutAxis_ >= 0) {
        const double side = keepUpper_ ? -1.0 : 1.0;
        const double da = dd[cutAxis_];
        const double oa = oo[cutAxis_];
        const double tp = (cutPosition_ - oa) / da;
        const double inside = side * (oa - cutPosition_);
        if (std::abs(da) < 1e-9) {
            if (inside > 0.0) return false;
        } else if (side * da > 0.0) {
            if (tp < tmax) tmax = tp;
        } else if (tp > tmin) {
            tmin = tp;
        }
    }
    tmax = std::min(tmax, limit);
    if (tmax <= tmin) return false;
    const double size[3] = {hi_.x - lo_.x, hi_.y - lo_.y, hi_.z - lo_.z};
    const int dims[3] = {nx_, ny_, nz_};
    double cell = 1e300;
    for (int i = 0; i < 3; ++i) cell = std::min(cell, size[i] / dims[i]);
    const double step = 0.35 * cell;
    const int maxSteps = static_cast<int>(std::min((tmax - tmin) / step + 2.0, 4000.0));
    double t = tmin + 1e-4 * step;
    for (int i = 0; i < maxSteps; ++i) {
        if (t > tmax) break;
        int idx[3];
        for (int k = 0; k < 3; ++k) {
            const double local = (oo[k] + dd[k] * t - box_lo[k]) / size[k] * dims[k];
            idx[k] = std::clamp(static_cast<int>(std::floor(local)), 0, dims[k] - 1);
        }
        if (pending_[(idx[2] * ny_ + idx[1]) * nx_ + idx[0]] != 0.0f) {
            if (hit) {
                hit->valid = true;
                hit->ix = idx[0];
                hit->iy = idx[1];
                hit->iz = idx[2];
            }
            return true;
        }
        t += step;
    }
    return false;
}

VoxelPick CutawayView::pickVoxel(const QPoint& position) const {
    VoxelPick pick;
    if (nx_ <= 0 || width() <= 0 || height() <= 0) return pick;
    const QMatrix4x4 inv = (projectionMatrix() * viewMatrix()).inverted();
    const float x = 2.0f * float(position.x()) / float(width()) - 1.0f;
    const float y = 1.0f - 2.0f * float(position.y()) / float(height());
    const QVector4D nearP = inv * QVector4D(x, y, -1.0f, 1.0f);
    const QVector4D farP = inv * QVector4D(x, y, 1.0f, 1.0f);
    const QVector3D o = nearP.toVector3DAffine();
    const QVector3D d = (farP.toVector3DAffine() - o).normalized();
    march(o, d, 1e300, &pick);
    return pick;
}

bool CutawayView::isVisiblePoint(const Vec3& point) const {
    const QVector3D o = cameraPosition();
    const QVector3D p(float(point.x), float(point.y), float(point.z));
    QVector3D d = p - o;
    const double length = d.length();
    if (length <= 0.0) return true;
    d /= float(length);
    const double cell = std::min({(hi_.x - lo_.x) / nx_, (hi_.y - lo_.y) / ny_, (hi_.z - lo_.z) / nz_});
    return !march(o, d, length - 0.8 * cell, nullptr);
}

void CutawayView::drawOutlines(QPainter& p) {
    if (!outlinesVisible_ || nx_ <= 0) return;
    auto drawSet = [&](const std::vector<outline::Segment>& segments, const QPen& pen) {
        p.setPen(pen);
        const int pieces = segments.size() > 4000 ? 1 : 6;
        for (const outline::Segment& s : segments) {
            for (int k = 0; k < pieces; ++k) {
                const Vec3 a = s.a + (s.b - s.a) * (double(k) / pieces);
                const Vec3 b = s.a + (s.b - s.a) * (double(k + 1) / pieces);
                const Vec3 m = (a + b) * 0.5;
                if (!isVisiblePoint(m)) continue;
                p.drawLine(project(QVector3D(float(a.x), float(a.y), float(a.z))), project(QVector3D(float(b.x), float(b.y), float(b.z))));
            }
        }
    };
    std::vector<outline::Segment> edges = outlineEdges_;
    if (cutAxis_ >= 0) edges = outline::clipToHalfSpace(edges, cutAxis_, cutPosition_, keepUpper_);
    drawSet(edges, QPen(QColor(235, 235, 235, 190), 1.0));
    if (cutAxis_ >= 0) drawSet(outlineSection_, QPen(QColor(255, 255, 255, 235), 1.6));
}


void CutawayView::mouseMoveEvent(QMouseEvent* e) {
    const QPoint d = e->pos() - lastMouse_;
    lastMouse_ = e->pos();
    if (e->buttons() & Qt::LeftButton) {
        yaw_ -= d.x() * 0.008;
        pitch_ = std::clamp(pitch_ + d.y() * 0.008, -1.5, 1.5);
        update();
    } else if (e->buttons() & (Qt::RightButton | Qt::MiddleButton)) {
        const QMatrix4x4 v = viewMatrix();
        const QVector3D right = v.inverted().mapVector(QVector3D(1, 0, 0));
        const QVector3D up = v.inverted().mapVector(QVector3D(0, 1, 0));
        const float scale = float(distance_ * 0.0022);
        target_ += (-right * float(d.x()) + up * float(d.y())) * scale;
        update();
    }
}

void CutawayView::wheelEvent(QWheelEvent* e) {
    const double steps = e->angleDelta().y() / 120.0;
    distance_ = std::clamp(distance_ * std::pow(0.88, steps), 1e-3, 1e6);
    update();
}

void CutawayView::mouseDoubleClickEvent(QMouseEvent*) {
    setStandardView(QStringLiteral("Isometric"));
}

}
