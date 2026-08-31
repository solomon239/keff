#include "transport/TransportModel.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "data/NuclearLibrary.h"
#include "data/ReferenceData.h"
#include "model/Scene.h"

namespace keff::transport {

namespace {

double distanceToWorld(const Aabb& box, const Vec3& r, const Vec3& u) {
    double best = kInf;
    for (int i = 0; i < 3; ++i) {
        if (u[i] > 0.0) best = std::min(best, (box.hi[i] - r[i]) / u[i]);
        else if (u[i] < 0.0) best = std::min(best, (box.lo[i] - r[i]) / u[i]);
    }
    return std::max(best, 0.0);
}

double boundsPadding(const Body& body, const Affine& pose) {
    std::vector<LeafInstance> leaves;
    scene::collectLeaves(body, pose, leaves);
    double pad = 0.0;
    for (const LeafInstance& leaf : leaves) {
        const PrimitiveKind kind = leaf.body->primitive;
        const bool curved = kind == PrimitiveKind::Sphere || kind == PrimitiveKind::Cylinder || kind == PrimitiveKind::Cone ||
                            kind == PrimitiveKind::Hemisphere || kind == PrimitiveKind::Tube;
        if (!curved) continue;
        bool aligned = true;
        for (const Vec3 axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}}) {
            const Vec3 v = leaf.world.applyDirection(axis);
            for (int i = 0; i < 3; ++i)
                if (std::abs(v[i]) > 1e-9 && std::abs(std::abs(v[i]) - 1.0) > 1e-9) aligned = false;
        }
        if (aligned) continue;
        const double radius = kind == PrimitiveKind::Cone ? std::max(leaf.body->params[0], leaf.body->params[1]) : leaf.body->params[0];
        pad = std::max(pad, 0.005 * radius);
    }
    return pad;
}

}

std::unique_ptr<TransportModel> TransportModel::build(const Project& project, const TransportOptions& options, QString* error,
                                                      QStringList* warnings, const Progress& progress) {
    auto report = [&](int p, const QString& s) {
        if (progress) progress(p, s);
    };
    auto fail = [&](const QString& message) -> std::unique_ptr<TransportModel> {
        if (error) *error = message;
        return nullptr;
    };
    NuclearLibrary& library = NuclearLibrary::instance();
    if (!library.status().loaded) return fail(QStringLiteral("No nuclear data library is loaded."));

    auto model = std::make_unique<TransportModel>();
    model->mode = project.mode;
    std::map<QString, int> nuclideIndex;
    auto nuclideFor = [&](const QString& name) -> int {
        const auto it = nuclideIndex.find(name);
        if (it != nuclideIndex.end()) return it->second;
        const int index = static_cast<int>(model->nuclides.size());
        nuclideIndex[name] = index;
        model->nuclides.push_back(nullptr);
        model->nuclideNames.push_back(name);
        return index;
    };

    const AdvancedSettings& adv = project.settings.advanced;
    const double globalTemperature = adv.temperatureK > 0.0 ? adv.temperatureK : options.temperatureK;
    const bool interpolate = adv.temperatureMethod == TemperatureMethod::Interpolation;
    model->temperatureInterpolation = interpolate;
    std::map<int, std::set<double>> nuclideTemps;
    std::map<int, std::set<double>> thermalTemps;
    std::map<QString, int> thermalIndex;
    auto thermalFor = [&](const QString& name, QString* problem) -> int {
        const auto it = thermalIndex.find(name);
        if (it != thermalIndex.end()) return it->second;
        const QString path = library.thermalPath(name);
        if (path.isEmpty()) {
            *problem = QStringLiteral("Thermal scattering table %1 is not in the nuclear data library.").arg(name);
            return -1;
        }
        try {
            auto table = ThermalScattering::load(path.toStdString(), name.toStdString(), globalTemperature);
            const int index = static_cast<int>(model->thermalTables.size());
            model->thermalTables.push_back(std::move(table));
            model->thermalNames.push_back(name);
            thermalIndex[name] = index;
            return index;
        } catch (const std::exception& e) {
            *problem = QStringLiteral("The thermal scattering table %1 could not be read (%2).").arg(name, QString::fromUtf8(e.what()));
            return -1;
        }
    };

    bool needNeutron = project.mode == SimMode::Eigenvalue;
    for (const Body& body : project.bodies)
        if (body.source.enabled && (body.source.particle == ParticleType::Neutron || (project.settings.nuclearReactions && project.settings.transportIons && (body.source.particle == ParticleType::Proton || body.source.particle == ParticleType::Alpha)))) needNeutron = true;

    auto buildMaterial = [&](const Material& source, const QString& label, QString* problem) -> int {
        const ResolvedMaterial resolved = resolveMaterial(source);
        if (!resolved.ok) {
            *problem = QStringLiteral("%1: %2").arg(label, resolved.errors.isEmpty() ? QStringLiteral("invalid material") : resolved.errors.first());
            return -1;
        }
        TransportMaterial m;
        m.name = label;
        m.hasThermal = !source.thermal.isEmpty();
        const double materialTemperature = source.temperatureK > 0.0 ? source.temperatureK : globalTemperature;
        m.kT = materialTemperature * 8.617333262e-5;
        m.massDensity = resolved.massDensity;
        for (const ResolvedNuclide& n : resolved.nuclides) {
            if (needNeutron && !library.hasNuclide(n.name)) {
                *problem = QStringLiteral("%1: %2 has no data in the nuclear library.").arg(label, n.name);
                return -1;
            }
            m.nuclide.push_back(nuclideFor(n.name));
            nuclideTemps[m.nuclide.back()].insert(materialTemperature);
            m.density.push_back(n.atomDensity);
            m.totalDensity += n.atomDensity;
        }
        m.thermalTable.assign(m.nuclide.size(), -1);
        m.thermalFraction.assign(m.nuclide.size(), 1.0);
        for (const ThermalAssignment& assignment : source.thermal) {
            if (assignment.table.isEmpty()) continue;
            const int table = thermalFor(assignment.table, problem);
            if (table < 0) return -1;
            thermalTemps[table].insert(materialTemperature);
            bool matched = false;
            for (std::size_t j = 0; j < m.nuclide.size(); ++j) {
                const QString& nuclideName = model->nuclideNames[m.nuclide[j]];
                if (!model->thermalTables[static_cast<std::size_t>(table)]->hasNuclide(nuclideName.toStdString())) continue;
                if (m.thermalTable[j] >= 0 && m.thermalTable[j] != table) {
                    *problem = QStringLiteral("%1: %2 appears in more than one thermal scattering table.").arg(label, nuclideName);
                    return -1;
                }
                m.thermalTable[j] = table;
                matched = true;
            }
            if (!matched) {
                *problem = QStringLiteral("%1: the thermal scattering table %2 matches no nuclide in the material.").arg(label, assignment.table);
                return -1;
            }
        }
        model->materials.push_back(std::move(m));
        return static_cast<int>(model->materials.size()) - 1;
    };

    QString problem;
    model->backgroundMaterial = buildMaterial(project.background, QStringLiteral("Background"), &problem);
    if (model->backgroundMaterial < 0) return fail(problem);

    int surfaceCounter = 0;
    const bool moving = (project.mode == SimMode::Transient || project.mode == SimMode::Eigenvalue) && project.hasMotion() && project.settings.timeSteps >= 1 && project.settings.endTime > project.settings.startTime;
    if (moving) {
        model->motionSteps = project.settings.timeSteps;
        model->motionStart = project.settings.startTime;
        model->motionWidth = (project.settings.endTime - project.settings.startTime) / model->motionSteps;
    }
    const int geometrySteps = moving ? model->motionSteps : 1;
    for (int step = 0; step < geometrySteps; ++step) {
        const double poseTime = moving ? model->motionStart + (step + 0.5) * model->motionWidth : 0.0;
        std::vector<TransportCell> built;
        for (const Body& body : project.bodies) {
            if (!body.isSolidCapable() || body.isHoleLike()) continue;
            const Affine pose = moving ? scene::motionAffine(body, poseTime) : Affine{};
            Region region;
            if (!scene::compileRegion(body, pose, &region)) continue;
            Region::assignSurfaceIds(region, surfaceCounter);
            TransportCell cell;
            cell.bodyId = body.id;
            cell.name = body.name;
            cell.box = scene::worldBounds(body, pose);
            if (step == 0) {
                cell.material = buildMaterial(body.material, body.name, &problem);
                if (cell.material < 0) return fail(problem);
            } else {
                if (built.size() >= model->cells.size()) return fail(QStringLiteral("The geometry changes its number of regions as bodies move."));
                cell.material = model->cells[built.size()].material;
            }
            cell.region = std::move(region);
            model->assembly.merge(cell.box);
            const double pad = boundsPadding(body, pose);
            for (int i = 0; i < 3; ++i) {
                cell.box.lo[i] -= pad;
                cell.box.hi[i] += pad;
            }
            built.push_back(std::move(cell));
        }
        if (step == 0) {
            model->cells = std::move(built);
            if (moving) model->stepCells.resize(static_cast<std::size_t>(geometrySteps));
        } else {
            if (built.size() != model->cells.size()) return fail(QStringLiteral("The geometry changes its number of regions as bodies move."));
            model->stepCells[static_cast<std::size_t>(step)] = std::move(built);
        }
    }
    if (model->cells.empty()) return fail(QStringLiteral("There are no solid bodies to simulate."));

    for (const Body& body : project.bodies) {
        if (body.kind == BodyKind::PointSource || body.kind == BodyKind::BeamSource) {
            SourceSpec s;
            s.kind = body.kind == BodyKind::PointSource ? SourceSpec::Kind::Point : SourceSpec::Kind::Beam;
            s.position = scene::localAffine(body).apply({});
            s.def = body.source;
            s.name = body.name;
            s.motions = body.motions;
            model->assembly.expand(s.position);
            if (moving && !body.motions.isEmpty())
                for (int step = 0; step < model->motionSteps; ++step) model->assembly.expand(scene::motionAffine(body.motions, model->motionStart + (step + 0.5) * model->motionWidth).apply(s.position));
            model->sources.push_back(std::move(s));
        } else if (body.source.enabled && body.isSolidCapable() && !body.isHoleLike()) {
            for (std::size_t i = 0; i < model->cells.size(); ++i) {
                if (model->cells[i].bodyId != body.id) continue;
                SourceSpec s;
                s.kind = SourceSpec::Kind::Volume;
                s.cell = static_cast<int>(i);
                s.def = body.source;
                s.name = body.name;
                model->sources.push_back(std::move(s));
            }
        }
    }

    for (SourceSpec& s : model->sources) {
        if (s.def.particle != ParticleType::Neutron)
            model->anyPhotonSource = true;
        if (s.def.spectrum == SpectrumType::Emission) {
            QString decayProblem;
            if (!DecayLibrary::instance().loadDefault(&decayProblem)) return fail(QStringLiteral("%1: %2").arg(s.name, decayProblem));
            for (const QString& candidate : EmissionTimeline::fissionCandidates(s.def, project.mode == SimMode::Transient && project.settings.includeDecay))
                if (library.hasNuclide(candidate)) nuclideFor(candidate);
        }
        if (s.def.spectrum == SpectrumType::Fission) {
            if (!library.hasNuclide(s.def.fissionNuclide)) return fail(QStringLiteral("%1: %2 is not in the nuclear library.").arg(s.name, s.def.fissionNuclide));
            s.spectrumNuclide = nuclideFor(s.def.fissionNuclide);
        }
    }

    const Vec3 size = model->assembly.size();
    const double margin = std::max(options.worldMargin, 0.25 * std::max({size.x, size.y, size.z}));
    model->world = model->assembly;
    for (int i = 0; i < 3; ++i) {
        model->world.lo[i] -= margin;
        model->world.hi[i] += margin;
    }

    for (std::size_t t = 0; t < model->thermalTables.size(); ++t) {
        const QString path = library.thermalPath(model->thermalNames[t]);
        try {
            const std::set<double>& wanted = thermalTemps[static_cast<int>(t)];
            model->thermalTables[t] = ThermalScattering::loadTemperatures(path.toStdString(), model->thermalNames[t].toStdString(),
                                                                          std::vector<double>(wanted.begin(), wanted.end()), interpolate, adv.temperatureTolerance);
        } catch (const std::exception& e) {
            return fail(QStringLiteral("The thermal scattering table %1 could not be read (%2).").arg(model->thermalNames[t], QString::fromUtf8(e.what())));
        }
    }

    report(5, QStringLiteral("Loading nuclear data"));
    const int total = static_cast<int>(model->nuclides.size());
    for (int i = 0; i < total; ++i) {
        const QString name = model->nuclideNames[i];
        report(5 + 85 * i / std::max(total, 1), QStringLiteral("Loading %1").arg(name));
        if (!needNeutron) continue;
        try {
            std::set<double> wanted = nuclideTemps[i];
            if (wanted.empty()) wanted.insert(globalTemperature);
            bool reverted = false;
            model->nuclides[static_cast<std::size_t>(i)] =
                Nuclide::loadTemperatures(library.neutronPath(name).toStdString(), name.toStdString(), std::vector<double>(wanted.begin(), wanted.end()), interpolate,
                                          adv.temperatureTolerance, &reverted);
            if (reverted && warnings) warnings->append(QStringLiteral("%1 has one library temperature; interpolation fell back to nearest.").arg(name));
        } catch (const std::exception& e) {
            return fail(QStringLiteral("The data for %1 could not be read (%2).").arg(name, QString::fromUtf8(e.what())));
        }
    }

    for (SourceSpec& s : model->sources) {
        if (s.def.spectrum != SpectrumType::Emission) continue;
        const bool timed = project.mode == SimMode::Transient;
        const double a = s.def.timed ? s.def.startTime : (timed ? project.settings.startTime : 0.0);
        const double b = s.def.timed ? s.def.stopTime : (timed ? project.settings.endTime : 0.0);
        QString decayProblem;
        EmissionTimeline timeline;
        const FissionDataLookup lookup = [&](const QString& name) -> const Nuclide* {
            const auto it = nuclideIndex.find(name);
            return it == nuclideIndex.end() ? nullptr : model->nuclides[static_cast<std::size_t>(it->second)].get();
        };
        if (!EmissionTimeline::build(s.def, timed ? project.settings.startTime : 0.0, a, b, timed && project.settings.includeDecay, lookup, &timeline, &decayProblem))
            return fail(QStringLiteral("%1: %2").arg(s.name, decayProblem));
        if (warnings && timeline.usesFissionData())
            warnings->append(QStringLiteral("%1: spontaneous-fission neutrons of %2 use the multiplicity and prompt spectrum of neutron-induced fission at 0.0253 eV from the nuclear data, which is an approximation of spontaneous fission.").arg(s.name, timeline.fissionNuclides()));
        model->emission.push_back(std::move(timeline));
        s.emission = static_cast<int>(model->emission.size()) - 1;
    }

    if (adv.dbrc && needNeutron) {
        model->resonance.enabled = true;
        model->resonance.energyMin = adv.dbrcMinEv;
        model->resonance.energyMax = adv.dbrcMaxEv;
        bool any = false;
        for (std::size_t i = 0; i < model->nuclides.size(); ++i) {
            Nuclide& nuc = *model->nuclides[i];
            const bool listed = adv.dbrcNuclides.isEmpty() ? !nuc.energy0K.empty() : adv.dbrcNuclides.contains(model->nuclideNames[static_cast<int>(i)]);
            if (!listed) continue;
            if (nuc.energy0K.empty())
                return fail(QStringLiteral("%1 cannot be treated as a resonant scatterer because the library has no 0 K elastic data for it.").arg(model->nuclideNames[static_cast<int>(i)]));
            nuc.resonant = true;
            any = true;
        }
        if (!any && warnings) warnings->append(QStringLiteral("Resonance scattering is on but no nuclide in the model has 0 K elastic data."));
    }

    for (TransportMaterial& m : model->materials)
        for (int n : m.nuclide)
            if (model->nuclides[static_cast<std::size_t>(n)]) m.fissionable |= model->nuclides[static_cast<std::size_t>(n)]->fissionable;

    if (adv.neutronPhotons && needNeutron) {
        model->neutronPhotons = true;
        model->anyPhotonSource = true;
        for (auto& nuc : model->nuclides) nuc->buildPhotonProduction();
    }

    if (model->anyPhotonSource) {
        model->transportElectrons = project.settings.transportElectrons;
        model->transportIons = project.settings.transportIons;
        model->transportReactions = project.settings.transportIons && project.settings.nuclearReactions;
        model->bremsstrahlung = project.settings.bremsstrahlung || model->transportElectrons || model->transportIons;
        std::map<QString, int> elementIndex;
        for (TransportMaterial& m : model->materials) {
            m.element.assign(m.nuclide.size(), -1);
            for (std::size_t j = 0; j < m.nuclide.size(); ++j) {
                const QString& nuclideName = model->nuclideNames[m.nuclide[j]];
                int k = 0;
                while (k < nuclideName.size() && nuclideName[k].isLetter()) ++k;
                const QString symbol = nuclideName.left(k);
                const auto it = elementIndex.find(symbol);
                if (it != elementIndex.end()) {
                    m.element[j] = it->second;
                    continue;
                }
                const QString path = library.photonPath(symbol);
                if (path.isEmpty())
                    return fail(QStringLiteral("%1: the nuclear data library has no photon data for the element %2.").arg(m.name, symbol));
                report(90, QStringLiteral("Loading photon data for %1").arg(symbol));
                try {
                    model->elements.push_back(PhotonInteraction::load(path.toStdString(), symbol.toStdString(), model->bremsstrahlung ? &model->bremsGrid : nullptr, 1000.0));
                } catch (const std::exception& e) {
                    return fail(QStringLiteral("The photon data for %1 could not be read (%2).").arg(symbol, QString::fromUtf8(e.what())));
                }
                model->elementNames.push_back(symbol);
                const int index = static_cast<int>(model->elements.size()) - 1;
                elementIndex[symbol] = index;
                m.element[j] = index;
            }
        }
        if (model->bremsstrahlung) {
            for (TransportMaterial& m : model->materials) {
                std::vector<BremsstrahlungComponent> components;
                for (std::size_t j = 0; j < m.nuclide.size(); ++j) components.push_back({model->elements[static_cast<std::size_t>(m.element[j])].get(), m.density[j]});
                if (components.empty() || m.massDensity <= 0.0) continue;
                m.ttb = buildMaterialBremsstrahlung(components, m.massDensity, model->bremsGrid);
                if (model->transportElectrons) m.charged = charged::buildElectronTables(components, m.massDensity, model->bremsGrid, 1.0e5, 1.0e3, 1.0e3);
                if (model->transportIons) {
                    std::vector<double> massNumbers;
                    for (std::size_t j = 0; j < m.nuclide.size(); ++j) {
                        const QString& name = model->nuclideNames[m.nuclide[j]];
                        int k = 0;
                        while (k < name.size() && name[k].isLetter()) ++k;
                        int d = k;
                        while (d < name.size() && name[d].isDigit()) ++d;
                        const int a = name.mid(k, d - k).toInt();
                        massNumbers.push_back(a > 0 ? a : 2.0 * model->elements[static_cast<std::size_t>(m.element[j])]->Z);
                    }
                    m.ions = charged::buildIonTables(components, massNumbers, m.massDensity);
                    m.ions->singleScattering = project.settings.ionSingleScattering;
                    if (model->transportReactions) {
                        std::vector<std::pair<std::string, double>> nuclideDensities;
                        for (std::size_t j = 0; j < m.nuclide.size(); ++j) nuclideDensities.push_back({model->nuclideNames[m.nuclide[j]].toStdString(), m.density[j]});
                        m.reactions = charged::buildReactionTables(nuclideDensities);
                    }
                }
            }
            for (double& e : model->bremsGrid.energy) e = std::log(e);
        }
    }
    for (const TransportCell& c : model->cells) {
        if (model->materials[static_cast<std::size_t>(c.material)].fissionable) {
            model->anyFissionable = true;
            model->fissionBox.merge(c.box);
        }
    }
    report(95, QStringLiteral("Preparing geometry"));
    model->buildCellTrees();
    return model;
}

void TransportModel::buildCellTrees(int minimumCells) {
    cellTrees.clear();
    if (static_cast<int>(cells.size()) < minimumCells) return;
    const int steps = stepCells.empty() ? 1 : static_cast<int>(stepCells.size());
    cellTrees.resize(static_cast<std::size_t>(steps));
    for (int step = 0; step < steps; ++step) {
        std::vector<Aabb> boxes;
        for (const TransportCell& c : cellsAt(step)) boxes.push_back(c.box);
        cellTrees[static_cast<std::size_t>(step)].build(boxes);
    }
}

bool TransportModel::pointInCell(int cell, const Vec3& r, int step) const {
    const TransportCell& c = cellsAt(step)[static_cast<std::size_t>(cell)];
    for (int i = 0; i < 3; ++i)
        if (r[i] < c.box.lo[i] - 1e-9 || r[i] > c.box.hi[i] + 1e-9) return false;
    return c.region.contains(r);
}

int TransportModel::findCell(const Vec3& r, const Vec3& u, int crossedId, int step) const {
    for (int i = 0; i < 3; ++i)
        if (r[i] < world.lo[i] || r[i] > world.hi[i]) return kOutside;
    const std::vector<TransportCell>& cells = cellsAt(step);
    if (const CellTree* tree = treeAt(step)) {
        return tree->firstContaining(r, kBackground, [&](int c) {
            const TransportCell& cell = cells[static_cast<std::size_t>(c)];
            for (int i = 0; i < 3; ++i)
                if (r[i] < cell.box.lo[i] - 1e-9 || r[i] > cell.box.hi[i] + 1e-9) return false;
            return cell.region.containsDirectional(r, u, crossedId);
        });
    }
    for (std::size_t c = 0; c < cells.size(); ++c) {
        const TransportCell& cell = cells[c];
        bool inside = true;
        for (int i = 0; i < 3; ++i)
            if (r[i] < cell.box.lo[i] - 1e-9 || r[i] > cell.box.hi[i] + 1e-9) {
                inside = false;
                break;
            }
        if (inside && cell.region.containsDirectional(r, u, crossedId)) return static_cast<int>(c);
    }
    return kBackground;
}

double TransportModel::distanceToBoundary(int cell, const Vec3& r, const Vec3& u, int lastId, int* hitId, int step) const {
    const std::vector<TransportCell>& cells = cellsAt(step);
    const double worldDistance = distanceToWorld(world, r, u);
    *hitId = -1;
    double best = worldDistance;
    if (cell >= 0) {
        int id = 0;
        const double d = cells[static_cast<std::size_t>(cell)].region.nextBoundary(r, u, lastId, &id);
        if (d < best) {
            best = d;
            *hitId = id;
        }
        return best;
    }
    const auto consider = [&](const TransportCell& c) {
        if (!rayHitsBox(c.box, r, u, best)) return;
        int id = 0;
        const double d = c.region.nextBoundary(r, u, lastId, &id);
        if (d < best) {
            best = d;
            *hitId = id;
        }
    };
    if (const CellTree* tree = treeAt(step)) {
        thread_local std::vector<int> candidates;
        tree->rayCandidates(r, u, best, candidates);
        for (const int c : candidates) consider(cells[static_cast<std::size_t>(c)]);
    } else {
        for (const TransportCell& c : cells) consider(c);
    }
    return best;
}

}
