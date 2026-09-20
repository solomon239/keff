#include "transport/ResultsIO.h"

#include <QFile>
#include <algorithm>
#include <cstring>
#include <QJsonArray>
#include <QJsonDocument>

namespace keff::transport {

namespace {

QString encode(const std::vector<double>& v) {
    return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(v.data()), static_cast<int>(v.size() * sizeof(double))).toBase64());
}

std::vector<double> decode(const QString& text) {
    const QByteArray raw = QByteArray::fromBase64(text.toLatin1());
    std::vector<double> v(static_cast<std::size_t>(raw.size()) / sizeof(double));
    if (!v.empty()) std::memcpy(v.data(), raw.constData(), v.size() * sizeof(double));
    return v;
}

QJsonObject estimateToJson(const Estimate& e) { return {{"mean", e.mean}, {"stdev", e.stdev}}; }

Estimate estimateFromJson(const QJsonObject& o) { return {o.value("mean").toDouble(), o.value("stdev").toDouble()}; }

QJsonArray vec(const Vec3& v) { return {v.x, v.y, v.z}; }

Vec3 vecFrom(const QJsonValue& value) {
    const QJsonArray a = value.toArray();
    return a.size() == 3 ? Vec3{a[0].toDouble(), a[1].toDouble(), a[2].toDouble()} : Vec3{};
}

}

QString scoreLabel(ScoreKind kind) {
    switch (kind) {
    case ScoreKind::Flux: return QStringLiteral("Flux");
    case ScoreKind::Total: return QStringLiteral("Total reaction rate");
    case ScoreKind::Scatter: return QStringLiteral("Scattering rate");
    case ScoreKind::Absorption: return QStringLiteral("Absorption rate");
    case ScoreKind::Fission: return QStringLiteral("Fission rate");
    case ScoreKind::NuFission: return QStringLiteral("Neutron production rate");
    case ScoreKind::Capture: return QStringLiteral("Capture rate");
    case ScoreKind::Heating: return QStringLiteral("Heating");
    case ScoreKind::Dose: return QStringLiteral("Effective dose (ICRP 116)");
    case ScoreKind::Reaction: return QStringLiteral("Reaction rate by MT number");
    case ScoreKind::Current: return QStringLiteral("Current density");
    }
    return {};
}

QJsonObject resultsToJson(const SimulationResults& r) {
    QJsonObject o;
    o["format"] = "KEFF Results";
    o["version"] = 1;
    o["mode"] = modeKey(r.mode);
    o["title"] = r.title;
    o["particles"] = static_cast<double>(r.particlesPerBatch);
    o["batches"] = r.batches;
    o["inactive"] = r.inactive;
    o["seconds"] = r.seconds;
    o["threads"] = r.threads;
    o["intensity"] = r.sourceIntensity;
    o["lost"] = static_cast<double>(r.lostParticles);
    o["histories"] = static_cast<double>(r.totalHistories);
    o["k_collision"] = estimateToJson(r.kCollision);
    o["k_absorption"] = estimateToJson(r.kAbsorption);
    o["k_tracklength"] = estimateToJson(r.kTracklength);
    o["k_combined"] = estimateToJson(r.kCombined);
    o["leakage"] = estimateToJson(r.leakage);
    o["warnings"] = QJsonArray::fromStringList(r.warnings);
    QJsonArray history;
    for (const BatchRecord& b : r.history)
        history.append(QJsonArray{b.active ? 1 : 0, b.kCollision, b.kAbsorption, b.kTracklength, b.kRunning, b.kRunningStdev, b.entropy, b.leakage});
    o["history"] = history;
    QJsonArray kSteps;
    for (const StepEstimate& e : r.kSteps)
        kSteps.append(QJsonArray{e.time, e.timeLo, e.timeHi, e.kCombined.mean, e.kCombined.stdev, e.kCollision.mean, e.kCollision.stdev, e.kAbsorption.mean, e.kAbsorption.stdev, e.kTracklength.mean, e.kTracklength.stdev, e.leakage.mean, e.leakage.stdev});
    if (!kSteps.isEmpty()) o["k_steps"] = kSteps;
    QJsonArray tallies;
    for (const TallyResult& t : r.tallies) {
        QJsonObject to;
        to["name"] = t.def.name;
        to["score"] = t.def.score;
        to["particles"] = QJsonArray::fromStringList(t.def.particles);
        to["e_min"] = t.def.energyMinEv;
        to["e_max"] = t.def.energyMaxEv;
        to["kind"] = static_cast<int>(t.score);
        to["nx"] = t.nx;
        to["ny"] = t.ny;
        to["nz"] = t.nz;
        to["lo"] = vec(t.lo);
        to["hi"] = vec(t.hi);
        to["units"] = t.units;
        to["nt"] = t.nt;
        to["time_lo"] = t.timeLo;
        to["time_hi"] = t.timeHi;
        to["particle"] = t.particle;
        to["ne"] = t.ne;
        to["edges"] = encode(t.energyEdges);
        to["energy_groups"] = t.def.energyGroups;
        to["mean"] = encode(t.mean);
        to["stdev"] = encode(t.stdev);
        tallies.append(to);
    }
    o["tallies"] = tallies;
    QJsonArray covariances;
    for (const TallyCovariance& c : r.covariances) covariances.append(QJsonObject{{"a", c.a}, {"b", c.b}, {"value", encode(c.value)}});
    o["covariances"] = covariances;
    return o;
}

bool resultsFromJson(const QJsonObject& o, SimulationResults* r, QString* error) {
    if (o.value("format").toString() != QLatin1String("KEFF Results")) {
        if (error) *error = QStringLiteral("This file is not a KEFF results file.");
        return false;
    }
    r->ok = true;
    r->mode = modeFromKey(o.value("mode").toString());
    r->title = o.value("title").toString();
    r->particlesPerBatch = static_cast<long long>(o.value("particles").toDouble());
    r->batches = o.value("batches").toInt();
    r->inactive = o.value("inactive").toInt();
    r->seconds = o.value("seconds").toDouble();
    r->threads = o.value("threads").toInt(1);
    r->sourceIntensity = o.value("intensity").toDouble();
    r->lostParticles = static_cast<long long>(o.value("lost").toDouble());
    r->totalHistories = static_cast<long long>(o.value("histories").toDouble());
    r->kCollision = estimateFromJson(o.value("k_collision").toObject());
    r->kAbsorption = estimateFromJson(o.value("k_absorption").toObject());
    r->kTracklength = estimateFromJson(o.value("k_tracklength").toObject());
    r->kCombined = estimateFromJson(o.value("k_combined").toObject());
    r->leakage = estimateFromJson(o.value("leakage").toObject());
    for (const QJsonValue& v : o.value("warnings").toArray()) r->warnings << v.toString();
    for (const QJsonValue& v : o.value("history").toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() < 8) continue;
        BatchRecord b;
        b.active = a[0].toInt() == 1;
        b.kCollision = a[1].toDouble();
        b.kAbsorption = a[2].toDouble();
        b.kTracklength = a[3].toDouble();
        b.kRunning = a[4].toDouble();
        b.kRunningStdev = a[5].toDouble();
        b.entropy = a[6].toDouble();
        b.leakage = a[7].toDouble();
        r->history.push_back(b);
    }
    for (const QJsonValue& v : o.value("k_steps").toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() < 13) continue;
        StepEstimate e;
        e.time = a[0].toDouble();
        e.timeLo = a[1].toDouble();
        e.timeHi = a[2].toDouble();
        e.kCombined = {a[3].toDouble(), a[4].toDouble()};
        e.kCollision = {a[5].toDouble(), a[6].toDouble()};
        e.kAbsorption = {a[7].toDouble(), a[8].toDouble()};
        e.kTracklength = {a[9].toDouble(), a[10].toDouble()};
        e.leakage = {a[11].toDouble(), a[12].toDouble()};
        r->kSteps.push_back(e);
    }
    for (const QJsonValue& v : o.value("tallies").toArray()) {
        const QJsonObject to = v.toObject();
        TallyResult t;
        t.def.name = to.value("name").toString();
        t.def.score = to.value("score").toString();
        t.def.particles.clear();
        for (const QJsonValue& p : to.value("particles").toArray()) t.def.particles << p.toString();
        t.def.energyMinEv = to.value("e_min").toDouble();
        t.def.energyMaxEv = to.value("e_max").toDouble();
        t.score = static_cast<ScoreKind>(to.value("kind").toInt());
        t.nx = to.value("nx").toInt(1);
        t.ny = to.value("ny").toInt(1);
        t.nz = to.value("nz").toInt(1);
        t.lo = vecFrom(to.value("lo"));
        t.hi = vecFrom(to.value("hi"));
        t.units = to.value("units").toString();
        t.nt = std::max(1, to.value("nt").toInt(1));
        t.timeLo = to.value("time_lo").toDouble();
        t.timeHi = to.value("time_hi").toDouble();
        t.particle = to.value("particle").toString(QStringLiteral("Neutron"));
        t.ne = std::max(1, to.value("ne").toInt(1));
        t.energyEdges = decode(to.value("edges").toString());
        t.def.energyGroups = t.ne;
        t.mean = decode(to.value("mean").toString());
        t.stdev = decode(to.value("stdev").toString());
        const std::size_t bins = static_cast<std::size_t>(t.nx) * static_cast<std::size_t>(t.ny) * static_cast<std::size_t>(t.nz) * static_cast<std::size_t>(t.slotCount()) * static_cast<std::size_t>(t.nt);
        if (t.mean.size() != bins || t.stdev.size() != bins) {
            if (error) *error = QStringLiteral("The results file is damaged.");
            return false;
        }
        r->tallies.push_back(std::move(t));
    }
    for (const QJsonValue& v : o.value("covariances").toArray()) {
        const QJsonObject co = v.toObject();
        TallyCovariance c;
        c.a = co.value("a").toInt();
        c.b = co.value("b").toInt();
        c.value = decode(co.value("value").toString());
        const int count = static_cast<int>(r->tallies.size());
        if (c.a < 0 || c.b < 0 || c.a >= count || c.b >= count || c.value.size() != r->tallies[static_cast<std::size_t>(c.a)].mean.size()) {
            if (error) *error = QStringLiteral("The results file is damaged.");
            return false;
        }
        r->covariances.push_back(std::move(c));
    }
    return true;
}

bool saveResults(const QString& path, const SimulationResults& results, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("The file could not be written: %1").arg(f.errorString());
        return false;
    }
    f.write(QJsonDocument(resultsToJson(results)).toJson(QJsonDocument::Compact));
    return true;
}

bool loadResults(const QString& path, SimulationResults* results, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("The file could not be opened: %1").arg(f.errorString());
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        if (error) *error = QStringLiteral("The file is not a valid KEFF file.");
        return false;
    }
    return resultsFromJson(doc.object(), results, error);
}

}
