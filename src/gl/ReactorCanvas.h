#pragma once

#include <QColor>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <memory>
#include <vector>

#include "gl/SoftRaster.h"
#include "model/ReactorScene.h"

namespace keff {

struct CanvasState {
    OrbitCamera camera;
    float power = 0.0f;
    int selected = -1;
    int hover = -1;
    bool cutaway = true;
    QColor top{0x44, 0x47, 0x4c};
    QColor bottom{0x1c, 0x1d, 0x1f};
};

class ReactorCanvas : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit ReactorCanvas(const ReactorScene* scene, QWidget* parent = nullptr);
    ~ReactorCanvas() override;

    void setState(const CanvasState& state);
    bool ready() const { return ready_; }
    bool failed() const { return failed_; }

signals:
    void initialisationFailed();

protected:
    void initializeGL() override;
    void paintGL() override;

private:
    struct Draw {
        unsigned firstIndex = 0;
        unsigned count = 0;
        int mesh = 0;
    };
    struct Locations {
        int mvp = -1, viewRot = -1, zScale = -1, offset = -1, selected = -1, hover = -1, power = -1, alphaScale = -1;
        int cutDir = -1, cutCos = -1, cutaway = -1, pass = -1, maskPart = -1, matData = -1;
    };
    struct SortKey {
        float depth;
        uint32_t first;
    };

    void uploadStatic();
    void releaseGpu();
    void drawOpaque(int pass);
    void drawOutlines(int vw, int vh, const QMatrix4x4& mvp);

    const ReactorScene* scene_;
    CanvasState state_;
    std::unique_ptr<QOpenGLShaderProgram> program_;
    std::unique_ptr<QOpenGLShaderProgram> background_;
    std::unique_ptr<QOpenGLShaderProgram> outlineProgram_;
    std::unique_ptr<QOpenGLFramebufferObject> maskFbo_;
    Locations loc_;
    unsigned staticVao_ = 0;
    unsigned staticVbo_ = 0;
    unsigned staticEbo_ = 0;
    unsigned transVao_ = 0;
    unsigned transVbo_ = 0;
    unsigned transEbo_ = 0;
    unsigned backgroundVao_ = 0;
    std::vector<Draw> draws_;
    std::vector<float> materialData_;
    std::vector<QVector3D> transCentroids_;
    std::vector<uint32_t> transTriangles_;
    unsigned transStaticVertices_ = 0;
    std::vector<SortKey> keys_;
    std::vector<uint32_t> sortedIndices_;
    std::vector<float> capVertices_;
    unsigned transIndexCount_ = 0;
    bool ready_ = false;
    bool failed_ = false;
};

}
