#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <set>
#include <vector>

#include "geometry/Primitives.h"
#include "geometry/TriMesh.h"
#include "model/AdvancedTransport.h"
#include "model/Material.h"
#include "model/Units.h"

namespace keff {

enum class SimMode { SteadyState, Eigenvalue, Transient };

QString modeName(SimMode mode);
QString modeKey(SimMode mode);
SimMode modeFromKey(const QString& key);

enum class ParticleType { Neutron, Proton, Electron, Photon, Alpha, HeavyIon };
enum class AngleType { Isotropic, Monodirectional, Cone, Cosine };
enum class SpectrumType { Monoenergetic, Discrete, Watt, Thermal, Fission, Emission };

QString particleName(ParticleType type);
QStringList particleNames();

struct SpectrumLine {
    double energyMeV = 1.0;
    double probability = 1.0;
};

struct SourceDef {
    bool enabled = false;
    ParticleType particle = ParticleType::Neutron;
    int heavyIonZ = 6;
    int heavyIonA = 12;
    double intensity = 1.0e6;
    AngleType angle = AngleType::Isotropic;
    Vec3 direction{0, 0, 1};
    double coneHalfAngle = 30.0;
    SpectrumType spectrum = SpectrumType::Monoenergetic;
    double energyMeV = 1.0;
    double wattA = 0.988;
    double wattB = 2.249;
    double temperatureK = 293.6;
    QString fissionNuclide = QStringLiteral("U235");
    QString emissionNuclide;
    QVector<SpectrumLine> lines;
    bool timed = false;
    double startTime = 0.0;
    double stopTime = 1.0;
    double beamRadius = 0.0;

    QJsonObject toJson() const;
    static SourceDef fromJson(const QJsonObject& object);
};

enum class MotionKind { Translate, Rotate };

struct Motion {
    MotionKind kind = MotionKind::Translate;
    Vec3 delta;
    Vec3 axis{0, 0, 1};
    Vec3 pivot;
    double angle = 0.0;
    double startTime = 0.0;
    double endTime = 1.0;

    QJsonObject toJson() const;
    static Motion fromJson(const QJsonObject& object);
};

enum class BodyKind { Primitive, Group, PointSource, BeamSource };

struct Transform {
    Vec3 position;
    Vec3 euler;
    Vec3 mirror{1, 1, 1};
};

struct Body {
    int id = 0;
    BodyKind kind = BodyKind::Primitive;
    QString name;
    bool autoName = true;
    bool visible = true;
    PrimitiveKind primitive = PrimitiveKind::Cuboid;
    ParamArray params{};
    std::shared_ptr<const SolidAsset> geometry;
    Transform transform;
    Vec3 pivot;
    Material material;
    SourceDef source;
    QVector<Motion> motions;
    std::vector<Body> children;

    bool isSolidCapable() const { return kind == BodyKind::Primitive || kind == BodyKind::Group; }
    bool isHoleLike() const;
    QString baseLabel() const;
};

struct TallyDef {
    QString name = QStringLiteral("Flux");
    QString score = QStringLiteral("flux");
    QStringList particles{QStringLiteral("Neutron")};
    double energyMinEv = 0.0;
    double energyMaxEv = 2.0e7;
    int resolution = 50;
    int energyGroups = 1;
    QString doseGeometry = QStringLiteral("ISO");
    int reactionMt = 18;
    int component = 2;
};

QStringList tallyScores();
QString tallyScoreLabel(const QString& score);

struct SimSettings {
    long long particlesPerBatch = 10000;
    int batches = 100;
    int inactiveBatches = 20;
    double startTime = 0.0;
    double endTime = 10.0;
    int timeSteps = 20;
    bool includeDecay = false;
    bool nuclearReactions = false;
    bool bremsstrahlung = true;
    bool transportElectrons = false;
    bool transportIons = false;
    bool ionSingleScattering = true;
    int seed = 1;
    AdvancedSettings advanced;
};

struct Project {
    QString title = QStringLiteral("Untitled");
    SimMode mode = SimMode::Eigenvalue;
    SimSettings settings;
    LengthUnit lengthUnit = LengthUnit::Centimetre;
    Material background;
    QVector<TallyDef> tallies;
    std::vector<Body> bodies;
    int nextId = 1;

    Body* find(int id);
    const Body* find(int id) const;
    Body* findTop(int id);
    int newId() { return nextId++; }
    bool hasMotion() const;
    bool hasTimedSource() const;
    bool isTimeDependent() const;
    void assignName(Body& body);
    void renumber(Body& body);
    void reassignIds(Body& body);

    QJsonObject toJson(bool embedGeometry = true) const;
    static Project fromJson(const QJsonObject& object);
};

QJsonObject bodyToJson(const Body& body, bool embedGeometry = true);
Body bodyFromJson(const QJsonObject& object);

}
