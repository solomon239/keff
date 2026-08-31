#pragma once

#include <QString>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "geometry/CellTree.h"
#include "geometry/Region.h"
#include "model/Project.h"
#include "transport/Bremsstrahlung.h"
#include "transport/NuclideData.h"
#include "transport/ResonanceScattering.h"
#include "transport/PhotonData.h"
#include "transport/DecaySource.h"
#include "transport/charged/ElectronPhysics.h"
#include "transport/charged/IonPhysics.h"
#include "transport/charged/ReactionPhysics.h"

namespace keff::transport {

struct TransportMaterial {
    QString name;
    std::vector<int> nuclide;
    std::vector<double> density;
    double totalDensity = 0.0;
    bool fissionable = false;
    double kT = 0.0;
    bool hasThermal = false;
    std::vector<int> thermalTable;
    std::vector<double> thermalFraction;
    std::vector<int> element;
    double massDensity = 0.0;
    std::unique_ptr<MaterialBremsstrahlung> ttb;
    std::unique_ptr<charged::ElectronTables> charged;
    std::unique_ptr<charged::IonTables> ions;
    std::unique_ptr<charged::ReactionTables> reactions;
};

struct TransportCell {
    int bodyId = 0;
    QString name;
    Region region;
    Aabb box;
    int material = 0;
};

struct SourceSpec {
    enum class Kind { Volume, Point, Beam };
    Kind kind = Kind::Point;
    int cell = -1;
    Vec3 position;
    SourceDef def;
    QString name;
    int spectrumNuclide = -1;
    QVector<Motion> motions;
    int emission = -1;
};

struct TransportOptions {
    double temperatureK = 293.6;
    double worldMargin = 50.0;
};

class TransportModel {
public:
    using Progress = std::function<void(int percent, const QString& stage)>;

    static std::unique_ptr<TransportModel> build(const Project& project, const TransportOptions& options, QString* error, QStringList* warnings,
                                                 const Progress& progress);

    std::vector<std::unique_ptr<Nuclide>> nuclides;
    std::vector<std::unique_ptr<PhotonInteraction>> elements;
    QStringList elementNames;
    bool temperatureInterpolation = false;
    bool neutronPhotons = false;
    ResonanceSettings resonance;
    bool anyPhotonSource = false;
    bool bremsstrahlung = false;
    bool transportElectrons = false;
    bool transportIons = false;
    bool transportReactions = false;
    BremsstrahlungGrid bremsGrid;
    std::vector<std::unique_ptr<ThermalScattering>> thermalTables;
    QStringList thermalNames;
    std::vector<TransportMaterial> materials;
    std::vector<TransportCell> cells;
    std::vector<std::vector<TransportCell>> stepCells;
    int motionSteps = 0;
    double motionStart = 0.0;
    double motionWidth = 0.0;
    std::vector<SourceSpec> sources;
    std::vector<EmissionTimeline> emission;
    int backgroundMaterial = 0;
    Aabb world;
    Aabb assembly;
    Aabb fissionBox;
    bool anyFissionable = false;
    SimMode mode = SimMode::Eigenvalue;
    QStringList nuclideNames;

    static constexpr int kBackground = -1;
    static constexpr int kOutside = -2;

    const std::vector<TransportCell>& cellsAt(int step) const { return (step <= 0 || stepCells.empty()) ? cells : stepCells[static_cast<std::size_t>(step)]; }
    bool geometryMoves() const { return motionSteps > 1; }
    int stepOf(double time) const {
        if (motionSteps <= 1) return 0;
        const int k = static_cast<int>((time - motionStart) / motionWidth);
        return k < 0 ? 0 : (k >= motionSteps ? motionSteps - 1 : k);
    }
    double stepEnd(int step) const { return motionStart + (step + 1) * motionWidth; }
    int findCell(const Vec3& r, const Vec3& u, int crossedId, int step = 0) const;
    int materialOf(int cell) const { return cell >= 0 ? cells[static_cast<std::size_t>(cell)].material : backgroundMaterial; }
    double distanceToBoundary(int cell, const Vec3& r, const Vec3& u, int lastId, int* hitId, int step = 0) const;
    bool pointInCell(int cell, const Vec3& r, int step = 0) const;

    static constexpr int kTreeMinimumCells = 12;
    std::vector<CellTree> cellTrees;
    void buildCellTrees(int minimumCells = kTreeMinimumCells);
    const CellTree* treeAt(int step) const {
        if (cellTrees.empty()) return nullptr;
        return &cellTrees[(step <= 0 || stepCells.empty()) ? 0 : static_cast<std::size_t>(step)];
    }
};

}
