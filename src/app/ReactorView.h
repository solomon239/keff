#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QTimer>
#include <QWidget>
#include <functional>

#include "gl/ReactorCanvas.h"
#include "gl/SoftRaster.h"
#include "model/ReactorScene.h"

namespace keff {

class ReactorOverlay : public QWidget {
public:
    explicit ReactorOverlay(QWidget* parent) : QWidget(parent) { setAttribute(Qt::WA_TransparentForMouseEvents); }
    std::function<void(QPainter&)> painter;

protected:
    void paintEvent(QPaintEvent*) override;
};

class ReactorView : public QWidget {
    Q_OBJECT
public:
    explicit ReactorView(QWidget* parent = nullptr);

    void setPower(double power);
    void setRodInsertion(double insertion);
    void setSelectedPart(ReactorPart part);
    ReactorPart selectedPart() const { return selected_; }
    void setRodsInteractive(bool enabled) { rodsInteractive_ = enabled; }
    void setPickingEnabled(bool enabled) { picking_ = enabled; }
    void focusOn(ReactorPart part);
    void resetView();
    OrbitCamera& camera() { return camera_; }
    void renderNow();
    bool usingGpu() const { return !fallback_; }
    void forceSoftware();

signals:
    void partClicked(ReactorPart part);
    void rodDragged(double insertion);

protected:
    void paintEvent(QPaintEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void showEvent(QShowEvent* e) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void leaveEvent(QEvent* e) override;

private:
    void requestRender(bool interactive);
    void pushState();
    void softwareRender();
    void ensurePick();
    QImage outline(ReactorPart part, const QColor& edge, int fillAlpha);
    void paintOverlay(QPainter& p);
    ReactorPart partAt(const QPointF& pos);
    void stepAnimation();
    void stepInertia();
    double rodPixelsPerStroke() const;
    bool settled() const;

    ReactorScene scene_;
    SoftRaster raster_;
    OrbitCamera camera_;
    OrbitCamera home_;
    ReactorCanvas* canvas_;
    ReactorOverlay* overlay_;
    bool fallback_ = false;
    bool pickDirty_ = true;
    int pickVersion_ = 0;
    QImage frame_;
    QSize frameSize_;
    double power_ = 0.0;
    ReactorPart selected_ = ReactorPart::None;
    ReactorPart hover_ = ReactorPart::None;
    bool rodsInteractive_ = false;
    bool picking_ = true;
    bool dirty_ = true;
    bool interactive_ = false;
    QTimer renderTimer_;
    QTimer settleTimer_;
    QTimer animTimer_;
    QTimer inertiaTimer_;
    QTimer pickTimer_;
    QElapsedTimer moveClock_;
    double msPerMegapixel_ = 60.0;
    float velYaw_ = 0.0f;
    float velPitch_ = 0.0f;
    QImage hoverOutline_;
    int hoverOutlineVersion_ = -1;
    ReactorPart hoverOutlinePart_ = ReactorPart::None;
    QPointF hoverPos_;

    enum class Drag { None, Orbit, Pan, Rods } drag_ = Drag::None;
    QPointF pressPos_;
    QPointF lastPos_;
    bool moved_ = false;
    double rodStart_ = 0.0;
    double rodPixels_ = 1.0;
    float animHeight_ = 12.8f;
    float animDistance_ = 54.0f;
};

}
