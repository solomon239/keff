#include "app/Document.h"

#include <QApplication>
#include <QClipboard>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMimeData>
#include <QSet>
#include <QUndoCommand>

namespace keff {

namespace {

const char* kClipboardMime = "application/x-keff-bodies";

QByteArray serializeProject(const Project& p) { return QJsonDocument(p.toJson(false)).toJson(QJsonDocument::Compact); }

bool writeFile(const QString& path, const QJsonObject& object, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("The file could not be written: %1").arg(file.errorString());
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    return true;
}

bool readFile(const QString& path, QJsonObject* object, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("The file could not be opened: %1").arg(file.errorString());
        return false;
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("The file is not a valid KEFF file.");
        return false;
    }
    *object = doc.object();
    return true;
}

}

class SnapshotCommand : public QUndoCommand {
public:
    SnapshotCommand(Document* doc, const QString& text, QByteArray before, QByteArray after, std::set<int> selBefore,
                    std::set<int> selAfter, int mergeId)
        : QUndoCommand(text),
          doc_(doc),
          before_(std::move(before)),
          after_(std::move(after)),
          selBefore_(std::move(selBefore)),
          selAfter_(std::move(selAfter)),
          mergeId_(mergeId) {}

    int id() const override { return mergeId_; }
    void undo() override { doc_->restore(before_, selBefore_); }
    void redo() override {
        if (first_) {
            first_ = false;
            return;
        }
        doc_->restore(after_, selAfter_);
    }
    bool mergeWith(const QUndoCommand* other) override {
        if (other->id() != mergeId_ || mergeId_ < 0) return false;
        const auto* o = static_cast<const SnapshotCommand*>(other);
        after_ = o->after_;
        selAfter_ = o->selAfter_;
        return true;
    }

private:
    Document* doc_;
    QByteArray before_;
    QByteArray after_;
    std::set<int> selBefore_;
    std::set<int> selAfter_;
    int mergeId_;
    bool first_ = true;
};

Document::Document(Project project, QObject* parent) : QObject(parent), project_(std::move(project)) {
    lastState_ = serializeProject(project_);
    lastBodies_ = project_.toJson(false).value(QStringLiteral("bodies"));
    undo_.setUndoLimit(200);
    connect(&undo_, &QUndoStack::cleanChanged, this, &Document::modifiedChanged);
    connect(&undo_, &QUndoStack::indexChanged, this, &Document::modifiedChanged);
}

Document::~Document() {
    QObject::disconnect(&undo_, nullptr, nullptr, nullptr);
    QObject::disconnect(this, nullptr, nullptr, nullptr);
}

QString Document::displayName() const {
    if (!filePath_.isEmpty()) return QFileInfo(filePath_).completeBaseName();
    return project_.title;
}

QByteArray Document::snapshot() const { return serializeProject(project_); }

QByteArray Document::snapshotTracked() {
    const QJsonObject object = project_.toJson(false);
    const QJsonValue bodies = object.value(QStringLiteral("bodies"));
    if (bodies != lastBodies_) {
        lastBodies_ = bodies;
        ++bodiesRevision_;
    }
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

void Document::restore(const QByteArray& state, const std::set<int>& selection) {
    const SimMode before = project_.mode;
    project_ = Project::fromJson(QJsonDocument::fromJson(state).object());
    lastState_ = state;
    lastBodies_ = project_.toJson(false).value(QStringLiteral("bodies"));
    ++bodiesRevision_;
    selection_.clear();
    for (int id : selection)
        if (project_.findTop(id)) selection_.insert(id);
    emit projectChanged();
    emit selectionChanged();
    if (before != project_.mode) emit modeChanged();
}

void Document::setSelection(const std::set<int>& ids) {
    std::set<int> valid;
    for (int id : ids)
        if (project_.findTop(id)) valid.insert(id);
    if (valid == selection_) return;
    selection_ = valid;
    emit selectionChanged();
}

void Document::selectOnly(int id) { setSelection({id}); }

void Document::selectAll() {
    std::set<int> all;
    for (const Body& b : project_.bodies) all.insert(b.id);
    setSelection(all);
}

void Document::clearSelection() { setSelection({}); }

void Document::setPlaybackTime(double t) {
    if (t == playbackTime_) return;
    playbackTime_ = t;
    emit playbackTimeChanged(t);
}

void Document::edit(const QString& text, const std::function<void(Project&)>& change, int mergeId) {
    const std::set<int> selBefore = selection_;
    const QByteArray before = lastState_;
    const SimMode modeBefore = project_.mode;
    change(project_);
    const QByteArray after = snapshotTracked();
    std::set<int> valid;
    for (int id : selection_)
        if (project_.findTop(id)) valid.insert(id);
    const bool selectionDropped = valid != selection_;
    selection_ = valid;
    if (after == before) {
        if (selectionDropped) emit selectionChanged();
        return;
    }
    lastState_ = after;
    undo_.push(new SnapshotCommand(this, text, before, after, selBefore, selection_, mergeId));
    emit projectChanged();
    if (selectionDropped || selBefore != selection_) emit selectionChanged();
    if (modeBefore != project_.mode) emit modeChanged();
}

void Document::editBody(int id, const QString& text, const std::function<void(Body&, Project&)>& change, int mergeId) {
    edit(
        text,
        [&](Project& p) {
            if (Body* b = p.find(id)) change(*b, p);
        },
        mergeId);
}

int Document::appendBody(Body body, bool select) {
    int id = 0;
    edit(QStringLiteral("Add %1").arg(body.baseLabel()), [&](Project& p) {
        p.reassignIds(body);
        if (body.autoName || body.name.isEmpty()) {
            body.autoName = true;
            p.assignName(body);
        }
        id = body.id;
        p.bodies.push_back(body);
    });
    if (select) selectOnly(id);
    return id;
}

int Document::addPrimitive(PrimitiveKind kind, const Vec3& basePosition) {
    Body b;
    b.kind = BodyKind::Primitive;
    b.primitive = kind;
    b.params = primitives::defaultParams(kind);
    b.transform.position = {basePosition.x, basePosition.y, basePosition.z};
    return appendBody(b, true);
}

int Document::addSource(BodyKind kind, const Vec3& position) {
    Body b;
    b.kind = kind;
    b.transform.position = position;
    b.source.enabled = true;
    b.source.direction = {0, 0, 1};
    if (kind == BodyKind::PointSource) b.source.angle = AngleType::Isotropic;
    if (kind == BodyKind::BeamSource) b.source.angle = AngleType::Monodirectional;
    return appendBody(b, true);
}

std::vector<Body> Document::selectedBodies() const {
    std::vector<Body> out;
    for (const Body& b : project_.bodies)
        if (selection_.count(b.id)) out.push_back(b);
    return out;
}

void Document::deleteSelection() {
    if (selection_.empty()) return;
    const std::set<int> ids = selection_;
    edit(QStringLiteral("Delete"), [&](Project& p) {
        p.bodies.erase(std::remove_if(p.bodies.begin(), p.bodies.end(), [&](const Body& b) { return ids.count(b.id) > 0; }),
                       p.bodies.end());
    });
}

void Document::copySelection() {
    const auto bodies = selectedBodies();
    if (bodies.empty()) return;
    QJsonArray array;
    for (const Body& b : bodies) array.append(bodyToJson(b));
    auto* mime = new QMimeData;
    const QByteArray payload = QJsonDocument(array).toJson(QJsonDocument::Compact);
    mime->setData(kClipboardMime, payload);
    mime->setText(QString::fromUtf8(payload));
    QApplication::clipboard()->setMimeData(mime);
}

void Document::cutSelection() {
    copySelection();
    deleteSelection();
}

bool Document::canPaste() const {
    const QMimeData* mime = QApplication::clipboard()->mimeData();
    return mime && mime->hasFormat(kClipboardMime);
}

void Document::paste() {
    const QMimeData* mime = QApplication::clipboard()->mimeData();
    if (!mime || !mime->hasFormat(kClipboardMime)) return;
    const QJsonArray array = QJsonDocument::fromJson(mime->data(kClipboardMime)).array();
    std::vector<Body> bodies;
    for (const QJsonValue& v : array) bodies.push_back(bodyFromJson(v.toObject()));
    if (bodies.empty()) return;
    std::set<int> created;
    edit(QStringLiteral("Paste"), [&](Project& p) {
        for (Body& b : bodies) {
            p.reassignIds(b);
            b.transform.position += Vec3{2.0, 2.0, 0.0};
            if (b.autoName) p.assignName(b);
            created.insert(b.id);
            p.bodies.push_back(b);
        }
    });
    setSelection(created);
}

void Document::duplicateSelection() {
    const auto bodies = selectedBodies();
    if (bodies.empty()) return;
    std::set<int> created;
    edit(QStringLiteral("Duplicate"), [&](Project& p) {
        for (Body b : bodies) {
            p.reassignIds(b);
            b.transform.position += Vec3{2.0, 2.0, 0.0};
            if (b.autoName) p.assignName(b);
            created.insert(b.id);
            p.bodies.push_back(b);
        }
    });
    setSelection(created);
}

bool Document::canGroup() const {
    if (selection_.size() < 2) return false;
    for (const Body& b : project_.bodies)
        if (selection_.count(b.id) && !b.isSolidCapable()) return false;
    return true;
}

bool Document::canUngroup() const {
    for (const Body& b : project_.bodies)
        if (selection_.count(b.id) && b.kind == BodyKind::Group) return true;
    return false;
}

bool Document::canMirrorOrAlign() const { return !selection_.empty(); }

void Document::groupSelection() {
    if (!canGroup()) return;
    const std::set<int> ids = selection_;
    int groupId = 0;
    edit(QStringLiteral("Group"), [&](Project& p) {
        Body group;
        group.kind = BodyKind::Group;
        group.id = p.newId();
        group.autoName = true;
        Aabb bounds;
        std::vector<Body> remaining;
        bool taken = false;
        for (Body& b : p.bodies) {
            if (!ids.count(b.id)) {
                remaining.push_back(std::move(b));
                continue;
            }
            bounds.merge(scene::worldBounds(b, Affine{}));
            if (!b.isHoleLike() && !taken) {
                group.material = b.material;
                taken = true;
            }
            if (b.source.enabled && !group.source.enabled) group.source = b.source;
            if (!b.motions.isEmpty() && group.motions.isEmpty()) group.motions = b.motions;
            b.source.enabled = false;
            b.motions.clear();
            group.children.push_back(std::move(b));
        }
        group.pivot = bounds.center();
        if (!taken) group.material = Material{};
        p.assignName(group);
        groupId = group.id;
        remaining.push_back(std::move(group));
        p.bodies = std::move(remaining);
    });
    selectOnly(groupId);
}

void Document::ungroupSelection() {
    if (!canUngroup()) return;
    const std::set<int> ids = selection_;
    std::set<int> created;
    edit(QStringLiteral("Ungroup"), [&](Project& p) {
        std::vector<Body> result;
        for (Body& b : p.bodies) {
            if (!ids.count(b.id) || b.kind != BodyKind::Group) {
                result.push_back(std::move(b));
                continue;
            }
            for (Body child : b.children) {
                scene::bakeIntoChild(child, b);
                created.insert(child.id);
                result.push_back(std::move(child));
            }
        }
        p.bodies = std::move(result);
    });
    setSelection(created);
}

void Document::align(int axis, AlignEdge edge) {
    if (selection_.size() < 2) return;
    const Aabb target = scene::selectionBounds(project_, selection_);
    const double value = edge == AlignEdge::Min ? target.lo[axis] : (edge == AlignEdge::Max ? target.hi[axis] : target.center()[axis]);
    edit(QStringLiteral("Align"), [&](Project& p) {
        for (Body& b : p.bodies) {
            if (!selection_.count(b.id)) continue;
            const Aabb box = scene::worldBounds(b, Affine{});
            const double current = edge == AlignEdge::Min ? box.lo[axis] : (edge == AlignEdge::Max ? box.hi[axis] : box.center()[axis]);
            Vec3 delta;
            delta[axis] = value - current;
            scene::translate(b, delta);
        }
    });
}

void Document::mirror(int axis) {
    if (selection_.empty()) return;
    const Aabb target = scene::selectionBounds(project_, selection_);
    const double plane = target.center()[axis];
    edit(QStringLiteral("Mirror"), [&](Project& p) {
        for (Body& b : p.bodies)
            if (selection_.count(b.id)) scene::mirrorAbout(b, axis, plane, Affine{});
    });
}

void Document::translateSelection(const Vec3& delta, int mergeId) {
    if (selection_.empty()) return;
    edit(
        QStringLiteral("Move"),
        [&](Project& p) {
            for (Body& b : p.bodies)
                if (selection_.count(b.id)) scene::translate(b, delta);
        },
        mergeId);
}

void Document::setBodyBasePosition(int id, const Vec3& base, int axisMask) {
    editBody(
        id, QStringLiteral("Move"),
        [&](Body& b, Project&) {
            const Vec3 current = scene::basePosition(scene::worldBounds(b, Affine{}));
            Vec3 delta;
            for (int i = 0; i < 3; ++i)
                if (axisMask & (1 << i)) delta[i] = base[i] - current[i];
            scene::translate(b, delta);
        },
        1000 + id * 8 + axisMask);
}

void Document::setMode(SimMode mode) {
    edit(QStringLiteral("Change simulation type"), [&](Project& p) {
        p.mode = mode;
        std::function<void(Body&)> strip = [&](Body& b) {
            if (mode == SimMode::SteadyState) {
                b.motions.clear();
                b.source.timed = false;
            }
            for (Body& c : b.children) strip(c);
        };
        if (mode == SimMode::SteadyState) {
            for (Body& b : p.bodies) strip(b);
            p.settings.includeDecay = false;
        }
        if (mode != SimMode::Transient) p.settings.includeDecay = false;
    });
}

void Document::setBodyMaterial(int id, const Material& material) {
    editBody(id, QStringLiteral("Change material"), [&](Body& b, Project& p) {
        b.material = material;
        if (b.autoName) p.assignName(b);
    });
}

void Document::renameBody(int id, const QString& name) {
    editBody(id, QStringLiteral("Rename"), [&](Body& b, Project& p) {
        const QString trimmed = name.trimmed();
        if (trimmed.isEmpty()) {
            b.autoName = true;
            p.assignName(b);
        } else {
            b.autoName = false;
            b.name = trimmed;
        }
    });
}

void Document::setResults(std::shared_ptr<const transport::SimulationResults> results) {
    results_ = std::move(results);
    emit resultsChanged();
}

void Document::markSaved(const QString& path) {
    filePath_ = path;
    forceModified_ = false;
    undo_.setClean();
    emit modifiedChanged();
}

bool Document::save(const QString& path, QString* error) {
    if (!writeFile(path, project_.toJson(), error)) return false;
    markSaved(path);
    return true;
}

bool Document::saveParts(const QString& path, const std::set<int>& ids, bool assembly, QString* error) {
    QJsonArray array;
    for (const Body& b : project_.bodies)
        if (ids.count(b.id)) array.append(bodyToJson(b));
    if (array.isEmpty()) {
        if (error) *error = QStringLiteral("Nothing is selected.");
        return false;
    }
    QJsonObject o;
    o["format"] = assembly ? "KEFF Assembly" : "KEFF Part";
    o["version"] = 1;
    o["bodies"] = array;
    return writeFile(path, o, error);
}

bool Document::importParts(const QString& path, QString* error) {
    QJsonObject o;
    if (!readFile(path, &o, error)) return false;
    const QString format = o.value("format").toString();
    if (format != QLatin1String("KEFF Part") && format != QLatin1String("KEFF Assembly")) {
        if (error) *error = QStringLiteral("This file is not a KEFF part or assembly.");
        return false;
    }
    std::vector<Body> bodies;
    for (const QJsonValue& v : o.value("bodies").toArray()) bodies.push_back(bodyFromJson(v.toObject()));
    std::set<int> created;
    edit(QStringLiteral("Import"), [&](Project& p) {
        for (Body& b : bodies) {
            p.reassignIds(b);
            if (b.autoName) p.assignName(b);
            created.insert(b.id);
            p.bodies.push_back(b);
        }
    });
    setSelection(created);
    return true;
}

bool Document::importGeometry(const QString& path, const geometry_import::Options& options, QStringList* warnings, QString* error) {
    geometry_import::Result result;
    if (!geometry_import::read(path, options, &result, error)) return false;
    std::vector<Body> bodies;
    for (geometry_import::Solid& solid : result.solids) {
        const Aabb box = solid.mesh.bounds();
        const Vec3 base = scene::basePosition(box);
        for (Vec3& v : solid.mesh.vertices) v -= base;
        Body b;
        b.kind = BodyKind::Primitive;
        b.primitive = PrimitiveKind::Mesh;
        b.params = {1.0, 0.0, 0.0, 0.0};
        b.geometry = SolidAsset::create(std::move(solid.mesh));
        if (!b.geometry) continue;
        b.transform.position = base;
        b.name = solid.name.trimmed().left(120);
        b.autoName = b.name.isEmpty();
        bodies.push_back(std::move(b));
    }
    std::set<int> created;
    edit(QStringLiteral("Import %1").arg(QFileInfo(path).fileName()), [&](Project& p) {
        QSet<QString> used;
        std::function<void(const Body&)> collect = [&](const Body& b) {
            used.insert(b.name);
            for (const Body& c : b.children) collect(c);
        };
        for (const Body& b : p.bodies) collect(b);
        for (Body& b : bodies) {
            p.reassignIds(b);
            if (b.autoName) {
                p.assignName(b);
            } else if (used.contains(b.name)) {
                int n = 2;
                while (used.contains(QStringLiteral("%1(%2)").arg(b.name).arg(n))) ++n;
                b.name = QStringLiteral("%1(%2)").arg(b.name).arg(n);
            }
            used.insert(b.name);
            created.insert(b.id);
            p.bodies.push_back(b);
        }
    });
    setSelection(created);
    if (warnings) *warnings = result.warnings;
    return true;
}

bool Document::load(const QString& path, Document** out, QString* error) {
    QJsonObject o;
    if (!readFile(path, &o, error)) return false;
    if (o.value("format").toString() != QLatin1String("KEFF Simulation")) {
        if (error) *error = QStringLiteral("This file is not a KEFF simulation.");
        return false;
    }
    Project p = Project::fromJson(o);
    int maxId = 0;
    std::function<void(const Body&)> scan = [&](const Body& b) {
        maxId = std::max(maxId, b.id);
        for (const Body& c : b.children) scan(c);
    };
    for (const Body& b : p.bodies) scan(b);
    p.nextId = std::max(p.nextId, maxId + 1);
    auto* doc = new Document(std::move(p));
    doc->filePath_ = path;
    *out = doc;
    return true;
}

}
