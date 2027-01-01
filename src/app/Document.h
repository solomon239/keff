#pragma once

#include <QObject>
#include <QUndoStack>
#include <functional>
#include <set>

#include "import/GeometryImport.h"
#include "model/Project.h"
#include "model/Scene.h"
#include "transport/Simulation.h"

namespace keff {

enum class AlignEdge { Min, Center, Max };

class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(Project project, QObject* parent = nullptr);
    ~Document() override;

    Project& project() { return project_; }
    const Project& project() const { return project_; }
    QUndoStack* undoStack() { return &undo_; }
    const std::set<int>& selection() const { return selection_; }
    QString filePath() const { return filePath_; }
    bool isModified() const { return !undo_.isClean() || forceModified_; }
    QString displayName() const;
    double playbackTime() const { return playbackTime_; }
    std::shared_ptr<const transport::SimulationResults> results() const { return results_; }
    void setResults(std::shared_ptr<const transport::SimulationResults> results);

    void setSelection(const std::set<int>& ids);
    void selectOnly(int id);
    void selectAll();
    void clearSelection();
    void setPlaybackTime(double t);

    void edit(const QString& text, const std::function<void(Project&)>& change, int mergeId = -1);
    void editBody(int id, const QString& text, const std::function<void(Body&, Project&)>& change, int mergeId = -1);

    int addPrimitive(PrimitiveKind kind, const Vec3& basePosition);
    int addSource(BodyKind kind, const Vec3& position);
    void deleteSelection();
    void duplicateSelection();
    void copySelection();
    void cutSelection();
    bool canPaste() const;
    void paste();
    void groupSelection();
    void ungroupSelection();
    void align(int axis, AlignEdge edge);
    void mirror(int axis);
    void translateSelection(const Vec3& delta, int mergeId = -1);
    void setBodyBasePosition(int id, const Vec3& base, int axisMask);
    void setMode(SimMode mode);
    void setBodyMaterial(int id, const Material& material);
    void renameBody(int id, const QString& name);

    bool canGroup() const;
    bool canUngroup() const;
    bool canMirrorOrAlign() const;

    bool save(const QString& path, QString* error);
    bool saveParts(const QString& path, const std::set<int>& ids, bool assembly, QString* error);
    bool importParts(const QString& path, QString* error);
    bool importGeometry(const QString& path, const geometry_import::Options& options, QStringList* warnings, QString* error);
    static bool load(const QString& path, Document** out, QString* error);

    void markSaved(const QString& path);
    quint64 bodiesRevision() const { return bodiesRevision_; }

signals:
    void projectChanged();
    void selectionChanged();
    void modifiedChanged();
    void playbackTimeChanged(double t);
    void modeChanged();
    void resultsChanged();

private:
    friend class SnapshotCommand;
    void restore(const QByteArray& state, const std::set<int>& selection);
    QByteArray snapshot() const;
    QByteArray snapshotTracked();
    int appendBody(Body body, bool select);
    std::vector<Body> selectedBodies() const;

    Project project_;
    QUndoStack undo_;
    std::set<int> selection_;
    QByteArray lastState_;
    QJsonValue lastBodies_;
    quint64 bodiesRevision_ = 1;
    QString filePath_;
    bool forceModified_ = false;
    double playbackTime_ = 0.0;
    std::shared_ptr<const transport::SimulationResults> results_;
};

}
