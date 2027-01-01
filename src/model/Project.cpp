#include "model/Project.h"

#include <QJsonArray>
#include <QSet>
#include <functional>

namespace keff {

namespace {

QJsonArray vecToJson(const Vec3& v) { return {v.x, v.y, v.z}; }

Vec3 vecFromJson(const QJsonValue& value, const Vec3& fallback = {}) {
    const QJsonArray a = value.toArray();
    if (a.size() != 3) return fallback;
    return {a[0].toDouble(), a[1].toDouble(), a[2].toDouble()};
}

void collectNames(const Body& body, QSet<QString>& names) {
    names.insert(body.name);
    for (const Body& c : body.children) collectNames(c, names);
}

Body* findIn(std::vector<Body>& list, int id) {
    for (Body& b : list) {
        if (b.id == id) return &b;
        if (Body* c = findIn(b.children, id)) return c;
    }
    return nullptr;
}

bool anyBody(const std::vector<Body>& list, const std::function<bool(const Body&)>& test) {
    for (const Body& b : list) {
        if (test(b) || anyBody(b.children, test)) return true;
    }
    return false;
}

}

QString modeName(SimMode mode) {
    switch (mode) {
    case SimMode::SteadyState: return QStringLiteral("Steady State");
    case SimMode::Eigenvalue: return QStringLiteral("Eigenvalue");
    case SimMode::Transient: return QStringLiteral("Transient");
    }
    return {};
}

QString modeKey(SimMode mode) {
    switch (mode) {
    case SimMode::SteadyState: return QStringLiteral("steady");
    case SimMode::Eigenvalue: return QStringLiteral("eigenvalue");
    case SimMode::Transient: return QStringLiteral("transient");
    }
    return {};
}

SimMode modeFromKey(const QString& key) {
    if (key == QLatin1String("steady")) return SimMode::SteadyState;
    if (key == QLatin1String("transient")) return SimMode::Transient;
    return SimMode::Eigenvalue;
}

QString particleName(ParticleType type) { return particleNames().value(static_cast<int>(type)); }

QStringList particleNames() {
    return {QStringLiteral("Neutron"), QStringLiteral("Proton"), QStringLiteral("Electron / Beta"),
            QStringLiteral("Photon"), QStringLiteral("Alpha"), QStringLiteral("Heavy Ion")};
}

QStringList tallyScores() {
    return {QStringLiteral("flux"), QStringLiteral("total"), QStringLiteral("scatter"), QStringLiteral("absorption"),
            QStringLiteral("fission"), QStringLiteral("nu-fission"), QStringLiteral("heating"), QStringLiteral("capture"),
            QStringLiteral("reaction"), QStringLiteral("current"), QStringLiteral("dose")};
}

QString tallyScoreLabel(const QString& score) {
    if (score == "flux") return QStringLiteral("Flux");
    if (score == "total") return QStringLiteral("Total reaction rate");
    if (score == "scatter") return QStringLiteral("Scattering rate");
    if (score == "absorption") return QStringLiteral("Absorption rate");
    if (score == "fission") return QStringLiteral("Fission rate");
    if (score == "nu-fission") return QStringLiteral("Neutron production rate");
    if (score == "heating") return QStringLiteral("Heating");
    if (score == "capture") return QStringLiteral("Capture rate");
    if (score == "reaction") return QStringLiteral("Reaction rate by MT number");
    if (score == "current") return QStringLiteral("Current density");
    if (score == "dose") return QStringLiteral("Effective dose (ICRP 116)");
    return score;
}

QJsonObject SourceDef::toJson() const {
    QJsonObject o;
    o["enabled"] = enabled;
    o["particle"] = static_cast<int>(particle);
    o["ion_z"] = heavyIonZ;
    o["ion_a"] = heavyIonA;
    o["intensity"] = intensity;
    o["angle"] = static_cast<int>(angle);
    o["direction"] = vecToJson(direction);
    o["cone_half_angle"] = coneHalfAngle;
    o["spectrum"] = static_cast<int>(spectrum);
    o["energy_mev"] = energyMeV;
    o["watt_a"] = wattA;
    o["watt_b"] = wattB;
    o["temperature"] = temperatureK;
    o["fission_nuclide"] = fissionNuclide;
    o["emission_nuclide"] = emissionNuclide;
    QJsonArray l;
    for (const SpectrumLine& s : lines) l.append(QJsonObject{{"e", s.energyMeV}, {"p", s.probability}});
    o["lines"] = l;
    o["timed"] = timed;
    o["start"] = startTime;
    o["stop"] = stopTime;
    o["beam_radius"] = beamRadius;
    return o;
}

SourceDef SourceDef::fromJson(const QJsonObject& o) {
    SourceDef s;
    s.enabled = o.value("enabled").toBool();
    s.particle = static_cast<ParticleType>(o.value("particle").toInt());
    s.heavyIonZ = o.value("ion_z").toInt(6);
    s.heavyIonA = o.value("ion_a").toInt(12);
    s.intensity = o.value("intensity").toDouble(1e6);
    s.angle = static_cast<AngleType>(o.value("angle").toInt());
    s.direction = vecFromJson(o.value("direction"), {0, 0, 1});
    s.coneHalfAngle = o.value("cone_half_angle").toDouble(30.0);
    s.spectrum = static_cast<SpectrumType>(o.value("spectrum").toInt());
    s.energyMeV = o.value("energy_mev").toDouble(1.0);
    s.wattA = o.value("watt_a").toDouble(0.988);
    s.wattB = o.value("watt_b").toDouble(2.249);
    s.temperatureK = o.value("temperature").toDouble(293.6);
    s.fissionNuclide = o.value("fission_nuclide").toString("U235");
    s.emissionNuclide = o.value("emission_nuclide").toString();
    for (const QJsonValue& v : o.value("lines").toArray())
        s.lines.append({v.toObject().value("e").toDouble(), v.toObject().value("p").toDouble()});
    s.timed = o.value("timed").toBool();
    s.startTime = o.value("start").toDouble();
    s.stopTime = o.value("stop").toDouble(1.0);
    s.beamRadius = o.value("beam_radius").toDouble();
    return s;
}

QJsonObject Motion::toJson() const {
    return {{"kind", static_cast<int>(kind)}, {"delta", vecToJson(delta)}, {"axis", vecToJson(axis)},
            {"pivot", vecToJson(pivot)},      {"angle", angle},            {"start", startTime},
            {"end", endTime}};
}

Motion Motion::fromJson(const QJsonObject& o) {
    Motion m;
    m.kind = static_cast<MotionKind>(o.value("kind").toInt());
    m.delta = vecFromJson(o.value("delta"));
    m.axis = vecFromJson(o.value("axis"), {0, 0, 1});
    m.pivot = vecFromJson(o.value("pivot"));
    m.angle = o.value("angle").toDouble();
    m.startTime = o.value("start").toDouble();
    m.endTime = o.value("end").toDouble(1.0);
    return m;
}

bool Body::isHoleLike() const {
    if (kind == BodyKind::Primitive) return material.hole;
    if (kind == BodyKind::Group) {
        if (children.empty()) return false;
        for (const Body& c : children)
            if (!c.isHoleLike()) return false;
        return true;
    }
    return false;
}

QString Body::baseLabel() const {
    switch (kind) {
    case BodyKind::PointSource: return QStringLiteral("Point Source");
    case BodyKind::BeamSource: return QStringLiteral("Beam Source");
    case BodyKind::Group:
    case BodyKind::Primitive: {
        if (material.hole) return QStringLiteral("Hole");
        const QString label = material.label();
        if (!label.isEmpty() && material.isAssigned()) return label;
        return kind == BodyKind::Group ? QStringLiteral("Group") : primitives::kindName(primitive);
    }
    }
    return {};
}

Body* Project::find(int id) { return findIn(bodies, id); }

const Body* Project::find(int id) const { return findIn(const_cast<std::vector<Body>&>(bodies), id); }

Body* Project::findTop(int id) {
    for (Body& b : bodies)
        if (b.id == id) return &b;
    return nullptr;
}

bool Project::hasMotion() const {
    return anyBody(bodies, [](const Body& b) { return !b.motions.isEmpty(); });
}

bool Project::hasTimedSource() const {
    return anyBody(bodies, [](const Body& b) { return b.source.enabled && b.source.timed; });
}

bool Project::isTimeDependent() const {
    return mode == SimMode::Transient || hasMotion() || hasTimedSource();
}

void Project::assignName(Body& body) {
    QSet<QString> used;
    for (const Body& b : bodies)
        if (b.id != body.id) collectNames(b, used);
    const QString label = body.baseLabel();
    int n = 1;
    while (used.contains(QStringLiteral("%1(%2)").arg(label).arg(n))) ++n;
    body.name = QStringLiteral("%1(%2)").arg(label).arg(n);
}

void Project::renumber(Body& body) {
    if (body.autoName) assignName(body);
}

void Project::reassignIds(Body& body) {
    body.id = newId();
    for (Body& c : body.children) reassignIds(c);
}

QJsonObject bodyToJson(const Body& b, bool embedGeometry) {
    QJsonObject o;
    o["id"] = b.id;
    o["kind"] = static_cast<int>(b.kind);
    o["name"] = b.name;
    o["auto_name"] = b.autoName;
    o["visible"] = b.visible;
    o["primitive"] = primitives::kindKey(b.primitive);
    if (b.geometry) {
        QJsonObject g{{"key", b.geometry->key()}};
        if (embedGeometry) g["data"] = QString::fromLatin1(b.geometry->encoded());
        o["geometry"] = g;
    }
    o["params"] = QJsonArray{b.params[0], b.params[1], b.params[2], b.params[3]};
    o["position"] = vecToJson(b.transform.position);
    o["euler"] = vecToJson(b.transform.euler);
    o["mirror"] = vecToJson(b.transform.mirror);
    o["pivot"] = vecToJson(b.pivot);
    o["material"] = b.material.toJson();
    o["source"] = b.source.toJson();
    QJsonArray motions;
    for (const Motion& m : b.motions) motions.append(m.toJson());
    o["motions"] = motions;
    QJsonArray kids;
    for (const Body& c : b.children) kids.append(bodyToJson(c, embedGeometry));
    o["children"] = kids;
    return o;
}

Body bodyFromJson(const QJsonObject& o) {
    Body b;
    b.id = o.value("id").toInt();
    b.kind = static_cast<BodyKind>(o.value("kind").toInt());
    b.name = o.value("name").toString();
    b.autoName = o.value("auto_name").toBool(true);
    b.visible = o.value("visible").toBool(true);
    bool ok = false;
    b.primitive = primitives::kindFromKey(o.value("primitive").toString(), &ok);
    if (o.contains("geometry")) {
        const QJsonObject g = o.value("geometry").toObject();
        b.geometry = SolidAsset::find(g.value("key").toString());
        if (!b.geometry) b.geometry = SolidAsset::decode(g.value("data").toString().toLatin1());
    }
    const QJsonArray p = o.value("params").toArray();
    for (int i = 0; i < 4 && i < p.size(); ++i) b.params[i] = p[i].toDouble();
    b.transform.position = vecFromJson(o.value("position"));
    b.transform.euler = vecFromJson(o.value("euler"));
    b.transform.mirror = vecFromJson(o.value("mirror"), {1, 1, 1});
    b.pivot = vecFromJson(o.value("pivot"));
    b.material = Material::fromJson(o.value("material").toObject());
    b.source = SourceDef::fromJson(o.value("source").toObject());
    for (const QJsonValue& v : o.value("motions").toArray()) b.motions.append(Motion::fromJson(v.toObject()));
    for (const QJsonValue& v : o.value("children").toArray()) b.children.push_back(bodyFromJson(v.toObject()));
    return b;
}

QJsonObject Project::toJson(bool embedGeometry) const {
    QJsonObject o;
    o["format"] = "KEFF Simulation";
    o["version"] = 1;
    o["title"] = title;
    o["mode"] = modeKey(mode);
    o["next_id"] = nextId;
    QJsonObject s;
    s["particles"] = static_cast<double>(settings.particlesPerBatch);
    s["batches"] = settings.batches;
    s["inactive"] = settings.inactiveBatches;
    s["t_start"] = settings.startTime;
    s["t_end"] = settings.endTime;
    s["steps"] = settings.timeSteps;
    s["decay"] = settings.includeDecay;
    s["reactions"] = settings.nuclearReactions;
    s["brems"] = settings.bremsstrahlung;
    s["transportElectrons"] = settings.transportElectrons;
    s["transportIons"] = settings.transportIons;
    s["ionSingleScattering"] = settings.ionSingleScattering;
    s["seed"] = settings.seed;
    s["advanced"] = settings.advanced.toJson();
    o["settings"] = s;
    if (lengthUnit != LengthUnit::Centimetre) o["length_unit"] = units::key(lengthUnit);
    o["background"] = background.toJson();
    QJsonArray tallyArray;
    for (const TallyDef& t : tallies) {
        tallyArray.append(QJsonObject{{"name", t.name},
                                      {"score", t.score},
                                      {"particles", QJsonArray::fromStringList(t.particles)},
                                      {"e_min", t.energyMinEv},
                                      {"e_max", t.energyMaxEv},
                                      {"resolution", t.resolution},
                                      {"energy_groups", t.energyGroups},
                                      {"dose_geometry", t.doseGeometry},
                                      {"reaction_mt", t.reactionMt},
                                      {"component", t.component}});
    }
    o["tallies"] = tallyArray;
    QJsonArray bodyArray;
    for (const Body& b : bodies) bodyArray.append(bodyToJson(b, embedGeometry));
    o["bodies"] = bodyArray;
    return o;
}

Project Project::fromJson(const QJsonObject& o) {
    Project p;
    p.title = o.value("title").toString("Untitled");
    p.mode = modeFromKey(o.value("mode").toString());
    p.nextId = o.value("next_id").toInt(1);
    const QJsonObject s = o.value("settings").toObject();
    p.settings.particlesPerBatch = static_cast<long long>(s.value("particles").toDouble(10000));
    p.settings.batches = s.value("batches").toInt(100);
    p.settings.inactiveBatches = s.value("inactive").toInt(20);
    p.settings.startTime = s.value("t_start").toDouble();
    p.settings.endTime = s.value("t_end").toDouble(10.0);
    p.settings.timeSteps = s.value("steps").toInt(20);
    p.settings.includeDecay = s.value("decay").toBool();
    p.settings.nuclearReactions = s.value("reactions").toBool();
    p.settings.bremsstrahlung = s.value("brems").toBool(true);
    p.settings.transportElectrons = s.value("transportElectrons").toBool(false);
    p.settings.transportIons = s.value("transportIons").toBool(false);
    p.settings.ionSingleScattering = s.value("ionSingleScattering").toBool(true);
    p.settings.seed = s.value("seed").toInt(1);
    p.lengthUnit = units::fromKey(o.value("length_unit").toString());
    p.settings.advanced = AdvancedSettings::fromJson(s.value("advanced").toObject());
    p.background = Material::fromJson(o.value("background").toObject());
    for (const QJsonValue& v : o.value("tallies").toArray()) {
        const QJsonObject t = v.toObject();
        TallyDef d;
        d.name = t.value("name").toString();
        d.score = t.value("score").toString("flux");
        d.particles.clear();
        for (const QJsonValue& pv : t.value("particles").toArray()) d.particles << pv.toString();
        d.energyMinEv = t.value("e_min").toDouble();
        d.energyMaxEv = t.value("e_max").toDouble(2e7);
        d.resolution = t.value("resolution").toInt(50);
        d.reactionMt = std::clamp(t.value("reaction_mt").toInt(18), 1, 999);
        d.component = std::clamp(t.value("component").toInt(2), 0, 2);
        d.doseGeometry = t.value("dose_geometry").toString(QStringLiteral("ISO"));
        d.energyGroups = std::clamp(t.value("energy_groups").toInt(1), 1, 200);
        p.tallies.append(d);
    }
    for (const QJsonValue& v : o.value("bodies").toArray()) p.bodies.push_back(bodyFromJson(v.toObject()));
    return p;
}

}
