#include "app/ReactorView.h"

#include <QMouseEvent>
#include <QOpenGLContext>
#include <QPainter>
#include <QShowEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "app/ReactorContent.h"
#include "app/Theme.h"

namespace keff {

namespace {

constexpr float kMinDistance = 9.0f;
constexpr float kMaxDistance = 80.0f;

bool glAvailable() {
    static const bool available = [] {
        QOpenGLContext context;
        QSurfaceFormat fmt;
        fmt.setVersion(3, 3);
        fmt.setProfile(QSurfaceFormat::CoreProfile);
        context.setFormat(fmt);
        return context.create();
    }();
    return available;
}

}

void ReactorOverlay::paintEvent(QPaintEvent*) {
    if (!painter) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    painter(p);
}

ReactorView::ReactorView(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumSize(360, 420);
    setFocusPolicy(Qt::ClickFocus);
    home_ = camera_;
    animHeight_ = camera_.target.z();
    animDistance_ = camera_.distance;
    fallback_ = !glAvailable();
    canvas_ = nullptr;
    if (!fallback_) {
        canvas_ = new ReactorCanvas(&scene_, this);
        connect(canvas_, &ReactorCanvas::initialisationFailed, this, &ReactorView::forceSoftware);
    }
    overlay_ = new ReactorOverlay(this);
    overlay_->painter = [this](QPainter& p) { paintOverlay(p); };
    renderTimer_.setSingleShot(true);
    settleTimer_.setSingleShot(true);
    settleTimer_.setInterval(220);
    animTimer_.setInterval(16);
    inertiaTimer_.setInterval(16);
    pickTimer_.setSingleShot(true);
    pickTimer_.setInterval(70);
    connect(&pickTimer_, &QTimer::timeout, this, [this] {
        if (drag_ != Drag::None || !settled()) return;
        const ReactorPart hit = partAt(hoverPos_);
        if (hit != hover_) {
            hover_ = hit;
            setCursor(hit == ReactorPart::None || !picking_ ? Qt::ArrowCursor : (hit == ReactorPart::ControlRods && rodsInteractive_ ? Qt::SizeVerCursor : Qt::PointingHandCursor));
            if (!fallback_) pushState();
        }
        overlay_->update();
    });
    connect(&renderTimer_, &QTimer::timeout, this, &ReactorView::renderNow);
    connect(&settleTimer_, &QTimer::timeout, this, [this] { requestRender(false); });
    connect(&animTimer_, &QTimer::timeout, this, &ReactorView::stepAnimation);
    connect(&inertiaTimer_, &QTimer::timeout, this, &ReactorView::stepInertia);
    moveClock_.start();
    pushState();
}

void ReactorView::forceSoftware() {
    if (fallback_) return;
    fallback_ = true;
    if (canvas_) canvas_->hide();
    pickDirty_ = true;
    requestRender(false);
}

void ReactorView::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    QTimer::singleShot(600, this, [this] {
        if (!fallback_ && canvas_ && (!canvas_->isValid() || !canvas_->ready())) forceSoftware();
    });
}

void ReactorView::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if (canvas_) canvas_->setGeometry(rect());
    overlay_->setGeometry(rect());
    overlay_->raise();
    pickDirty_ = true;
    requestRender(true);
    settleTimer_.start();
}

bool ReactorView::settled() const {
    return drag_ == Drag::None && !animTimer_.isActive() && !inertiaTimer_.isActive();
}

void ReactorView::setPower(double power) {
    power = std::clamp(power, 0.0, 1.4);
    if (std::fabs(power - power_) < 0.002) return;
    power_ = power;
    requestRender(true);
    settleTimer_.start();
}

void ReactorView::setRodInsertion(double insertion) {
    if (std::fabs(insertion - scene_.rodInsertion()) < 0.0008) return;
    scene_.setRodInsertion(insertion);
    pickDirty_ = true;
    requestRender(true);
    settleTimer_.start();
}

void ReactorView::setSelectedPart(ReactorPart part) {
    if (part == selected_) return;
    selected_ = part;
    requestRender(false);
    overlay_->update();
}

void ReactorView::focusOn(ReactorPart part) {
    if (part == ReactorPart::None) {
        animHeight_ = home_.target.z();
        animDistance_ = home_.distance;
    } else {
        const ReactorPartInfo& info = reactorPartInfo(part);
        animHeight_ = info.focusHeight;
        animDistance_ = info.focusDistance;
    }
    animTimer_.start();
}

void ReactorView::resetView() {
    inertiaTimer_.stop();
    camera_.yaw = home_.yaw;
    camera_.pitch = home_.pitch;
    animHeight_ = home_.target.z();
    animDistance_ = home_.distance;
    animTimer_.start();
}

void ReactorView::stepAnimation() {
    const float dz = animHeight_ - camera_.target.z();
    const float dd = animDistance_ - camera_.distance;
    if (std::fabs(dz) < 0.03f && std::fabs(dd) < 0.06f) {
        camera_.target.setZ(animHeight_);
        camera_.distance = animDistance_;
        animTimer_.stop();
        requestRender(false);
        return;
    }
    camera_.target.setZ(camera_.target.z() + dz * 0.2f);
    camera_.distance += dd * 0.2f;
    requestRender(true);
    settleTimer_.start();
}

void ReactorView::stepInertia() {
    camera_.yaw += velYaw_;
    camera_.pitch = std::clamp(camera_.pitch + velPitch_, -0.30f, 0.95f);
    velYaw_ *= 0.92f;
    velPitch_ *= 0.92f;
    if (std::fabs(velYaw_) < 0.0005f && std::fabs(velPitch_) < 0.0005f) {
        inertiaTimer_.stop();
        requestRender(false);
        return;
    }
    requestRender(true);
}

void ReactorView::pushState() {
    CanvasState s;
    s.camera = camera_;
    s.power = static_cast<float>(power_);
    s.selected = selected_ == ReactorPart::None ? -1 : static_cast<int>(selected_);
    s.hover = hover_ == ReactorPart::None ? -1 : static_cast<int>(hover_);
    s.top = theme::palette().viewportTop;
    s.bottom = theme::palette().viewportBottom;
    if (canvas_) canvas_->setState(s);
}

void ReactorView::requestRender(bool interactive) {
    pickDirty_ = true;
    if (!fallback_) {
        pushState();
        return;
    }
    dirty_ = true;
    interactive_ = interactive;
    if (!renderTimer_.isActive()) renderTimer_.start(0);
}

void ReactorView::renderNow() {
    if (!fallback_) {
        pushState();
        overlay_->update();
        return;
    }
    softwareRender();
}

void ReactorView::softwareRender() {
    if (!dirty_) return;
    dirty_ = false;
    const qreal dpr = devicePixelRatioF();
    const int w = std::max(32, static_cast<int>(width() * dpr));
    const int h = std::max(32, static_cast<int>(height() * dpr));
    const double megapixels = static_cast<double>(w) * h / 1.0e6;
    const double targetMs = interactive_ ? 26.0 : 280.0;
    const double maxQ = interactive_ ? 1.3 : 2.2;
    const double minQ = interactive_ ? 0.55 : 1.0;
    const double q = std::clamp(std::sqrt(targetMs / (std::max(1.0, msPerMegapixel_) * megapixels)), minQ, maxQ);
    const int rw = std::max(32, static_cast<int>(w * q));
    const int rh = std::max(32, static_cast<int>(h * q));
    RasterOptions o;
    o.width = rw;
    o.height = rh;
    o.power = static_cast<float>(power_);
    o.selectedPart = static_cast<int>(selected_);
    o.backgroundTop = theme::palette().viewportTop;
    o.backgroundBottom = theme::palette().viewportBottom;
    QElapsedTimer cost;
    cost.start();
    QImage img = raster_.render(scene_, camera_, o);
    const double elapsed = static_cast<double>(cost.nsecsElapsed()) / 1.0e6;
    msPerMegapixel_ = 0.6 * msPerMegapixel_ + 0.4 * (elapsed / (static_cast<double>(rw) * rh / 1.0e6));
    if (q > 1.02) img = img.scaled(w, h, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    frame_ = img;
    frameSize_ = QSize(rw, rh);
    pickDirty_ = false;
    ++pickVersion_;
    update();
    overlay_->update();
}

void ReactorView::ensurePick() {
    if (fallback_ || !pickDirty_) return;
    pickDirty_ = false;
    ++pickVersion_;
    const qreal dpr = devicePixelRatioF();
    const double scale = 0.6;
    RasterOptions o;
    o.idsOnly = true;
    o.width = std::max(160, static_cast<int>(width() * dpr * scale));
    o.height = std::max(160, static_cast<int>(height() * dpr * scale));
    o.power = static_cast<float>(power_);
    raster_.render(scene_, camera_, o);
    frameSize_ = QSize(o.width, o.height);
}

QImage ReactorView::outline(ReactorPart part, const QColor& edgeColor, int fillAlpha) {
    const int w = raster_.imageWidth(), h = raster_.imageHeight();
    const auto& ids = raster_.partIds();
    if (part == ReactorPart::None || ids.size() != static_cast<size_t>(w) * h || w < 8) return QImage();
    const uint8_t id = static_cast<uint8_t>(part);
    const double pixelsPerWidgetPixel = static_cast<double>(w) / std::max(1, width());
    const int t = std::max(2, static_cast<int>(pixelsPerWidgetPixel * 1.5 + 0.5));
    const int d = std::max(1, static_cast<int>(t * 0.72));
    const int offsets[8][2] = {{t, 0}, {-t, 0}, {0, t}, {0, -t}, {d, d}, {-d, d}, {d, -d}, {-d, -d}};
    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    const QRgb fill = qPremultiply(qRgba(edgeColor.red(), edgeColor.green(), edgeColor.blue(), fillAlpha));
    const QRgb edge = qPremultiply(qRgba(edgeColor.red(), edgeColor.green(), edgeColor.blue(), 240));
    for (int y = 0; y < h; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const size_t row = static_cast<size_t>(y) * w;
        for (int x = 0; x < w; ++x) {
            if (ids[row + x] != id) continue;
            bool border = false;
            for (const auto& o : offsets) {
                const int nx = x + o[0], ny = y + o[1];
                if (nx < 0 || ny < 0 || nx >= w || ny >= h || ids[static_cast<size_t>(ny) * w + nx] != id) {
                    border = true;
                    break;
                }
            }
            line[x] = border ? edge : fill;
        }
    }
    return img;
}

void ReactorView::paintEvent(QPaintEvent*) {
    if (!fallback_) return;
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (frame_.isNull()) {
        p.fillRect(rect(), theme::palette().viewportBottom);
        return;
    }
    p.drawImage(rect(), frame_);
}

void ReactorView::paintOverlay(QPainter& p) {
    const auto& pal = theme::palette();
    const bool still = settled();
    if (still && fallback_ && picking_ && hover_ != ReactorPart::None && hover_ != selected_) {
        ensurePick();
        if (hoverOutlineVersion_ != pickVersion_ || hoverOutlinePart_ != hover_) {
            hoverOutline_ = outline(hover_, QColor(255, 255, 255), 40);
            hoverOutlineVersion_ = pickVersion_;
            hoverOutlinePart_ = hover_;
        }
        if (!hoverOutline_.isNull()) p.drawImage(rect(), hoverOutline_);
    }
    QFont nf = font();
    nf.setPointSizeF(10.5);
    nf.setBold(true);
    p.setFont(nf);
    const QFontMetricsF fm(nf);
    auto chip = [&](const QString& text, const QPointF& anchor, const QColor& accent) {
        const qreal w = fm.horizontalAdvance(text) + 26;
        const qreal h = fm.height() + 12;
        QRectF r(anchor.x() + 16, anchor.y() + 18, w, h);
        if (r.right() > width() - 6) r.moveRight(anchor.x() - 12);
        if (r.bottom() > height() - 6) r.moveBottom(anchor.y() - 12);
        r.moveLeft(std::max(6.0, r.left()));
        r.moveTop(std::max(6.0, r.top()));
        p.setPen(QPen(accent, 1.2));
        p.setBrush(QColor(22, 24, 28, 232));
        p.drawRoundedRect(r, 4, 4);
        p.setBrush(accent);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(QRectF(r.left() + 8, r.center().y() - 4, 8, 8), 2, 2);
        p.setPen(QColor(240, 240, 240));
        p.drawText(r.adjusted(22, 0, -4, 0), Qt::AlignLeft | Qt::AlignVCenter, text);
    };
    if (selected_ != ReactorPart::None) chip(ReactorScene::partName(selected_), QPointF(-6, -12), pal.selection);
    if (hover_ != ReactorPart::None && drag_ == Drag::None && hover_ != selected_) chip(ReactorScene::partName(hover_), hoverPos_, ReactorScene::partColor(hover_));
    QFont hf = font();
    hf.setPointSizeF(8.5);
    p.setFont(hf);
    p.setPen(pal.textMuted);
    const QString hint = rodsInteractive_ ? QStringLiteral("Hover: component name   Click: details   Drag: rotate   Wheel: zoom   Right-drag: pan   Drag the control rods to adjust power")
                                          : QStringLiteral("Hover: component name   Click: details   Drag: rotate   Wheel: zoom   Right-drag: pan");
    p.drawText(QRectF(10, height() - 24, width() - 20, 18), Qt::AlignLeft | Qt::AlignVCenter, hint);
}

ReactorPart ReactorView::partAt(const QPointF& pos) {
    ensurePick();
    const int iw = raster_.imageWidth(), ih = raster_.imageHeight();
    if (iw < 8 || ih < 8) return ReactorPart::None;
    const int x = static_cast<int>(pos.x() * iw / std::max(1, width()));
    const int y = static_cast<int>(pos.y() * ih / std::max(1, height()));
    if (x < 0 || y < 0 || x >= iw || y >= ih) return ReactorPart::None;
    const uint8_t id = raster_.partIds()[static_cast<size_t>(y) * iw + x];
    if (id >= static_cast<uint8_t>(ReactorPart::Count)) return ReactorPart::None;
    return static_cast<ReactorPart>(id);
}

double ReactorView::rodPixelsPerStroke() const {
    const QPointF a = projectPoint(camera_, QVector3D(0, 0, ReactorScene::coreBottom()), width(), height());
    const QPointF b = projectPoint(camera_, QVector3D(0, 0, ReactorScene::coreBottom() + ReactorScene::rodStroke()), width(), height());
    return std::max(30.0, std::fabs(a.y() - b.y()));
}

void ReactorView::mousePressEvent(QMouseEvent* e) {
    setFocus();
    pressPos_ = lastPos_ = e->position();
    moved_ = false;
    if (e->button() == Qt::LeftButton) {
        if (rodsInteractive_ && partAt(e->position()) == ReactorPart::ControlRods) {
            drag_ = Drag::Rods;
            rodStart_ = scene_.rodInsertion();
            rodPixels_ = rodPixelsPerStroke();
        } else {
            drag_ = Drag::Orbit;
        }
    } else if (e->button() == Qt::RightButton || e->button() == Qt::MiddleButton) {
        drag_ = Drag::Pan;
    }
    animTimer_.stop();
    inertiaTimer_.stop();
    velYaw_ = velPitch_ = 0.0f;
    moveClock_.restart();
}

void ReactorView::mouseMoveEvent(QMouseEvent* e) {
    const QPointF pos = e->position();
    if (drag_ == Drag::None) {
        hoverPos_ = pos;
        if (!settled() || (pickDirty_ && !fallback_)) {
            pickTimer_.start();
            overlay_->update();
            return;
        }
        const ReactorPart hit = partAt(pos);
        if (hit != hover_) {
            hover_ = hit;
            setCursor(hit == ReactorPart::None || !picking_ ? Qt::ArrowCursor : (hit == ReactorPart::ControlRods && rodsInteractive_ ? Qt::SizeVerCursor : Qt::PointingHandCursor));
            if (!fallback_) pushState();
        }
        overlay_->update();
        return;
    }
    const QPointF d = pos - lastPos_;
    if ((pos - pressPos_).manhattanLength() > 3) moved_ = true;
    lastPos_ = pos;
    if (drag_ == Drag::Orbit) {
        const float dyaw = -static_cast<float>(d.x()) * 0.008f;
        const float dpitch = static_cast<float>(d.y()) * 0.006f;
        camera_.yaw += dyaw;
        camera_.pitch = std::clamp(camera_.pitch + dpitch, -0.30f, 0.95f);
        velYaw_ = 0.5f * velYaw_ + 0.5f * dyaw;
        velPitch_ = 0.5f * velPitch_ + 0.5f * dpitch;
        moveClock_.restart();
        requestRender(true);
        settleTimer_.start();
    } else if (drag_ == Drag::Pan) {
        const float perPixel = camera_.distance * std::tan(camera_.fovY * 0.5f) * 2.0f / std::max(1, height()) / camera_.zScale;
        camera_.target.setZ(std::clamp(camera_.target.z() + static_cast<float>(d.y()) * perPixel, -3.0f, 28.0f));
        animHeight_ = camera_.target.z();
        requestRender(true);
        settleTimer_.start();
    } else if (drag_ == Drag::Rods) {
        const double ins = std::clamp(rodStart_ + (pos.y() - pressPos_.y()) / rodPixels_, 0.0, 1.0);
        emit rodDragged(ins);
    }
}

void ReactorView::mouseReleaseEvent(QMouseEvent* e) {
    const bool wasClick = !moved_ && e->button() == Qt::LeftButton;
    const bool wasOrbit = drag_ == Drag::Orbit && moved_;
    drag_ = Drag::None;
    animHeight_ = camera_.target.z();
    animDistance_ = camera_.distance;
    if (wasClick && picking_) {
        const ReactorPart hit = partAt(e->position());
        if (hit != ReactorPart::None) emit partClicked(hit);
    }
    if (wasOrbit && moveClock_.elapsed() < 70 && (std::fabs(velYaw_) > 0.004f || std::fabs(velPitch_) > 0.004f)) {
        inertiaTimer_.start();
    } else {
        requestRender(false);
    }
}

void ReactorView::wheelEvent(QWheelEvent* e) {
    const float steps = static_cast<float>(e->angleDelta().y()) / 120.0f;
    inertiaTimer_.stop();
    animDistance_ = std::clamp(animDistance_ * std::pow(0.88f, steps), kMinDistance, kMaxDistance);
    animHeight_ = camera_.target.z();
    animTimer_.start();
    e->accept();
}

void ReactorView::leaveEvent(QEvent*) {
    if (hover_ != ReactorPart::None) {
        hover_ = ReactorPart::None;
        if (!fallback_) pushState();
        overlay_->update();
    }
}

}
