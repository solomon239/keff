#include "model/Validator.h"
#include "transport/DecaySource.h"

#include <QSet>
#include <algorithm>

#include "data/NuclearLibrary.h"
#include "data/ReferenceData.h"
#include "model/Scene.h"

namespace keff {

namespace {

using Severity = CheckIssue::Severity;

void add(CheckResult& r, Severity s, const QString& message, int bodyId = 0) { r.issues.append({s, message, bodyId}); }

double halton(int index, int base) {
    double f = 1.0, result = 0.0;
    int i = index;
    while (i > 0) {
        f /= base;
        result += f * (i % base);
        i /= base;
    }
    return result;
}

void checkSource(CheckResult& r, const Body& b, const SourceDef& s, SimMode mode, const SimSettings& settings) {
    const QString name = b.name;
    if (s.intensity <= 0.0) add(r, Severity::Error, QStringLiteral("%1: source intensity must be above zero.").arg(name), b.id);
    const bool ionSource = s.particle == ParticleType::Proton || s.particle == ParticleType::Alpha || s.particle == ParticleType::HeavyIon;
    if (ionSource && !settings.transportIons)
        add(r, Severity::Error, QStringLiteral("%1: proton, alpha and heavy-ion sources require Transport protons, alpha particles and heavy ions to be enabled (Setup, Run settings).").arg(name), b.id);
    if (ionSource && mode == SimMode::Eigenvalue)
        add(r, Severity::Error, QStringLiteral("%1: proton, alpha and heavy-ion sources require a fixed-source run.").arg(name), b.id);
    if (ionSource && (s.spectrum == SpectrumType::Watt || s.spectrum == SpectrumType::Fission || s.spectrum == SpectrumType::Thermal))
        add(r, Severity::Error, QStringLiteral("%1: ion sources require a single energy or an energy list.").arg(name), b.id);
    if (s.particle == ParticleType::Electron && !settings.transportElectrons)
        add(r, Severity::Error, QStringLiteral("%1: electron sources require Transport electrons and positrons to be enabled (Setup, Run settings).").arg(name), b.id);
    if (s.particle == ParticleType::Electron && mode == SimMode::Eigenvalue)
        add(r, Severity::Error, QStringLiteral("%1: electron sources require a fixed-source run.").arg(name), b.id);
    if (s.particle == ParticleType::Electron && (s.spectrum == SpectrumType::Watt || s.spectrum == SpectrumType::Fission || s.spectrum == SpectrumType::Thermal))
        add(r, Severity::Error, QStringLiteral("%1: electron sources require a single energy or an energy list.").arg(name), b.id);
    if (s.particle == ParticleType::Photon && mode == SimMode::Eigenvalue)
        add(r, Severity::Error, QStringLiteral("%1: photon sources require a fixed-source run.").arg(name), b.id);
    if (s.particle == ParticleType::HeavyIon && (s.heavyIonZ < 1 || s.heavyIonA < s.heavyIonZ))
        add(r, Severity::Error, QStringLiteral("%1: heavy ion requires 1 ≤ Z ≤ A.").arg(name), b.id);
    if (s.particle == ParticleType::Photon && (s.spectrum == SpectrumType::Watt || s.spectrum == SpectrumType::Fission || s.spectrum == SpectrumType::Thermal))
        add(r, Severity::Error, QStringLiteral("%1: photon sources require a single energy or an energy list.").arg(name), b.id);
    if (s.spectrum == SpectrumType::Monoenergetic && s.energyMeV <= 0.0)
        add(r, Severity::Error, QStringLiteral("%1: source energy must be above zero.").arg(name), b.id);
    if (s.spectrum == SpectrumType::Discrete) {
        double sum = 0.0;
        for (const SpectrumLine& l : s.lines) sum += l.probability;
        if (s.lines.isEmpty() || sum <= 0.0)
            add(r, Severity::Error, QStringLiteral("%1: the energy list requires at least one line with a nonzero probability.").arg(name), b.id);
    }
    if (s.spectrum == SpectrumType::Emission) {
        NuclideName id;
        if (!ReferenceData::parseNuclide(s.emissionNuclide, &id))
            add(r, Severity::Error, QStringLiteral("%1: select the nuclide whose emissions define this source.").arg(name), b.id);
        else if (const QString problem = transport::emissionProblem(s); !problem.isEmpty())
            add(r, Severity::Error, QStringLiteral("%1: %2").arg(name, problem), b.id);
    }
    if (s.angle == AngleType::Monodirectional && s.direction.norm2() == 0.0)
        add(r, Severity::Error, QStringLiteral("%1: the source direction cannot be zero.").arg(name), b.id);
    if (s.timed) {
        if (mode == SimMode::SteadyState)
            add(r, Severity::Error, QStringLiteral("%1: time functions require a Transient or Eigenvalue project.").arg(name), b.id);
        if (s.startTime >= s.stopTime)
            add(r, Severity::Error, QStringLiteral("%1: the source stop time must be after its start time.").arg(name), b.id);
        if (s.startTime > settings.endTime || s.stopTime < settings.startTime)
            add(r, Severity::Warning, QStringLiteral("%1: the source is never active within the simulated time range.").arg(name), b.id);
    }
}

void checkMaterial(CheckResult& r, const Body& owner, const Material& m, const NuclearLibrary& library, bool neutronData) {
    const ResolvedMaterial resolved = resolveMaterial(m);
    for (const QString& e : resolved.errors) add(r, Severity::Error, QStringLiteral("%1: %2").arg(owner.name, e), owner.id);
    for (const QString& w : resolved.warnings) add(r, Severity::Warning, QStringLiteral("%1: %2").arg(owner.name, w), owner.id);
    if (!resolved.ok) return;
    QSet<QString> present;
    for (const ResolvedNuclide& n : resolved.nuclides) {
        present.insert(n.name);
        if (neutronData && library.status().loaded && !library.hasNuclide(n.name))
            add(r, Severity::Error, QStringLiteral("%1: %2 has no data in the loaded nuclear library.").arg(owner.name, n.name), owner.id);
        if (!neutronData && library.status().loaded) {
            int k = 0;
            while (k < n.name.size() && n.name[k].isLetter()) ++k;
            const QString symbol = n.name.left(k);
            if (!library.hasPhotonElement(symbol))
                add(r, Severity::Error, QStringLiteral("%1: the loaded library has no photon data for %2.").arg(owner.name, symbol), owner.id);
        }
    }
    for (const ThermalAssignment& t : m.thermal) {
        if (!present.contains(t.nuclide))
            add(r, Severity::Error, QStringLiteral("%1: scattering table %2 is assigned to %3, which is not in the material.").arg(owner.name, t.table, t.nuclide), owner.id);
        if (library.status().loaded && !library.thermalTables().contains(t.table))
            add(r, Severity::Error, QStringLiteral("%1: scattering table %2 is not in the loaded library.").arg(owner.name, t.table), owner.id);
    }
}

}

int CheckResult::count(CheckIssue::Severity severity) const {
    int n = 0;
    for (const CheckIssue& i : issues) n += i.severity == severity;
    return n;
}

CheckResult runCheck(const Project& project, const ProgressCallback& progress, const std::atomic<bool>* cancel) {
    CheckResult result;
    const NuclearLibrary& library = NuclearLibrary::instance();
    auto report = [&](int p, const QString& s) {
        if (progress) progress(p, s);
    };
    auto cancelled = [&]() {
        if (cancel && cancel->load()) {
            result.cancelled = true;
            return true;
        }
        return false;
    };

    report(2, QStringLiteral("Verifying project settings"));
    if (!library.status().loaded)
        add(result, Severity::Error, QStringLiteral("No nuclear data library is loaded. Select a library in Settings ▸ Nuclear Data."));
    if (project.bodies.empty()) add(result, Severity::Error, QStringLiteral("The model is empty. Add at least one body."));

    const SimSettings& st = project.settings;
    if (st.particlesPerBatch <= 0) add(result, Severity::Error, QStringLiteral("Particles per batch must be above zero."));
    if (st.batches <= 0) add(result, Severity::Error, QStringLiteral("The number of batches must be above zero."));
    if (project.mode == SimMode::Eigenvalue && st.inactiveBatches >= st.batches)
        add(result, Severity::Error, QStringLiteral("Inactive batches must be fewer than the total number of batches."));
    if (project.isTimeDependent()) {
        if (st.endTime <= st.startTime) add(result, Severity::Error, QStringLiteral("The end time must be after the start time."));
        if (st.timeSteps < 1) add(result, Severity::Error, QStringLiteral("At least one time step is required."));
    }
    if (project.tallies.isEmpty())
        add(result, Severity::Error, QStringLiteral("No results are defined for collection. Add a result in Setup ▸ Results to Collect."));
    for (const TallyDef& t : project.tallies) {
        if (t.particles.isEmpty()) add(result, Severity::Error, QStringLiteral("%1: at least one particle type must be selected.").arg(t.name));
        if (t.energyMinEv >= t.energyMaxEv) add(result, Severity::Error, QStringLiteral("%1: the minimum energy must be below the maximum energy.").arg(t.name));
    }
    if (cancelled()) return result;

    bool neutronData = project.mode == SimMode::Eigenvalue;
    for (const Body& b : project.bodies)
        if (b.source.enabled && b.source.particle == ParticleType::Neutron) neutronData = true;

    report(10, QStringLiteral("Verifying bodies and materials"));
    if (project.background.isAssigned() || !project.background.components.isEmpty()) {
        Body bg;
        bg.name = QStringLiteral("Background material");
        checkMaterial(result, bg, project.background, library, neutronData);
    } else {
        add(result, Severity::Error, QStringLiteral("The background material is not set."));
    }

    int sourceCount = 0;
    bool hasActinide = false;
    const ReferenceData& ref = ReferenceData::instance();
    for (const Body& b : project.bodies) {
        std::vector<LeafInstance> leaves;
        scene::collectLeaves(b, Affine{}, leaves);
        if (b.kind == BodyKind::Primitive || b.kind == BodyKind::Group) {
            const bool hole = b.isHoleLike();
            if (hole) {
                add(result, Severity::Warning, QStringLiteral("%1 is a hole that is not grouped with a solid and therefore has no effect. Select the hole and a solid, then apply Group.").arg(b.name), b.id);
            } else {
                if (!b.material.isAssigned()) {
                    add(result, Severity::Error, QStringLiteral("%1 has no material assigned. Assign a material in its Material section.").arg(b.name), b.id);
                } else {
                    checkMaterial(result, b, b.material, library, neutronData);
                    const ResolvedMaterial rm = resolveMaterial(b.material);
                    for (const ResolvedNuclide& n : rm.nuclides) {
                        NuclideName id;
                        if (ReferenceData::parseNuclide(n.name, &id) && ref.atomicNumber(id.symbol) >= 89) hasActinide = true;
                    }
                }
                if (b.kind == BodyKind::Group) {
                    bool anySolid = false;
                    for (const Body& c : b.children) anySolid |= !c.isHoleLike();
                    if (!anySolid) add(result, Severity::Error, QStringLiteral("%1 contains only holes.").arg(b.name), b.id);
                }
            }
            for (const LeafInstance& leaf : leaves) {
                if (leaf.body->kind != BodyKind::Primitive) continue;
                if (leaf.body->primitive == PrimitiveKind::Mesh) {
                    if (!leaf.body->geometry)
                        add(result, Severity::Error, QStringLiteral("%1: the imported geometry is missing or damaged. Import the file again.").arg(leaf.body->name), b.id);
                    else if (!leaf.body->geometry->closed())
                        add(result, Severity::Error, QStringLiteral("%1: the imported surface is not watertight, so it does not enclose a volume. Repair it in the CAD program (close gaps, remove duplicate faces) and import it again.").arg(leaf.body->name), b.id);
                }
                const ParamArray& p = leaf.body->params;
                const auto& specs = primitives::paramSpecs(leaf.body->primitive);
                for (std::size_t i = 0; i < specs.size(); ++i)
                    if (p[i] < specs[i].minimum || (specs[i].minimum > 0 && p[i] <= 0.0))
                        add(result, Severity::Error, QStringLiteral("%1: %2 is too small.").arg(leaf.body->name, specs[i].label), b.id);
                if (leaf.body->primitive == PrimitiveKind::Tube && p[1] >= p[0])
                    add(result, Severity::Error, QStringLiteral("%1: the inner radius must be smaller than the outer radius.").arg(leaf.body->name), b.id);
                if (leaf.body->primitive == PrimitiveKind::Cone && p[0] <= 0.0)
                    add(result, Severity::Error, QStringLiteral("%1: the base radius must be above zero.").arg(leaf.body->name), b.id);
            }
        }
        if (b.source.enabled) {
            ++sourceCount;
            checkSource(result, b, b.source, project.mode, st);
        }
        for (const Motion& m : b.motions) {
            if (project.mode == SimMode::SteadyState)
                add(result, Severity::Error, QStringLiteral("%1: motion requires a Transient or Eigenvalue project.").arg(b.name), b.id);
            if (m.endTime <= m.startTime)
                add(result, Severity::Error, QStringLiteral("%1: a motion must end after it starts.").arg(b.name), b.id);
            if (m.kind == MotionKind::Rotate && m.axis.norm2() == 0.0)
                add(result, Severity::Error, QStringLiteral("%1: the rotation axis cannot be zero.").arg(b.name), b.id);
            if (m.startTime > st.endTime || m.endTime < st.startTime)
                add(result, Severity::Warning, QStringLiteral("%1: a motion lies completely outside the simulated time range.").arg(b.name), b.id);
        }
    }
    if (project.mode != SimMode::Eigenvalue && sourceCount == 0)
        add(result, Severity::Error, QStringLiteral("No source is defined. Enable a body as a source or add a point or beam source."));
    if (project.mode == SimMode::Eigenvalue && !hasActinide && sourceCount == 0)
        add(result, Severity::Warning, QStringLiteral("An eigenvalue run requires fissile material; no actinide was found in any material."));
    if (cancelled()) return result;

    report(25, QStringLiteral("Detecting overlapping bodies"));
    std::vector<double> times{st.startTime};
    if (project.hasMotion()) times = {st.startTime, 0.5 * (st.startTime + st.endTime), st.endTime};

    struct Entry {
        const Body* body;
        Region region;
        Aabb bounds;
        bool tessellated;
    };
    QSet<QString> reported;
    for (std::size_t ti = 0; ti < times.size(); ++ti) {
        std::vector<Entry> entries;
        for (const Body& b : project.bodies) {
            if (!b.isSolidCapable() || b.isHoleLike()) continue;
            const Affine pose = scene::motionAffine(b, times[ti]);
            Region region;
            if (!scene::compileRegion(b, pose, &region)) continue;
            std::vector<LeafInstance> leaves;
            scene::collectLeaves(b, pose, leaves);
            bool tessellated = false;
            for (const LeafInstance& leaf : leaves) tessellated |= leaf.body->kind == BodyKind::Primitive && leaf.body->primitive == PrimitiveKind::Mesh;
            entries.push_back({&b, std::move(region), scene::worldBounds(b, pose), tessellated});
        }
        const std::size_t pairs = entries.size() * (entries.size() > 0 ? entries.size() - 1 : 0) / 2;
        std::size_t done = 0;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            for (std::size_t j = i + 1; j < entries.size(); ++j, ++done) {
                if (cancelled()) return result;
                if (done % 16 == 0 && pairs > 0)
                    report(25 + static_cast<int>(70.0 * (ti + static_cast<double>(done) / pairs) / times.size()),
                           QStringLiteral("Detecting overlapping bodies"));
                if (!entries[i].bounds.overlaps(entries[j].bounds)) continue;
                const Aabb box = entries[i].bounds.intersection(entries[j].bounds);
                if (!box.valid()) continue;
                const Vec3 size = box.size();
                const double boxVolume = size.x * size.y * size.z;
                constexpr int samples = 30000;
                int hits = 0;
                for (int s = 1; s <= samples; ++s) {
                    const Vec3 p{box.lo.x + size.x * halton(s, 2), box.lo.y + size.y * halton(s, 3), box.lo.z + size.z * halton(s, 5)};
                    if (entries[i].region.contains(p) && entries[j].region.contains(p)) ++hits;
                }
                if (hits == 0) continue;
                const QString key = QStringLiteral("%1|%2").arg(entries[i].body->id).arg(entries[j].body->id);
                if (reported.contains(key)) continue;
                reported.insert(key);
                const double volume = boxVolume * hits / samples;
                QString when;
                if (times.size() > 1) when = QStringLiteral(" at t = %1 s").arg(times[ti], 0, 'g', 5);
                if ((entries[i].tessellated || entries[j].tessellated) && hits < samples / 200) {
                    add(result, Severity::Warning,
                        QStringLiteral("%1 and %2 overlap slightly (about %3 cm³%4). If they only touch in the CAD model this comes from tessellation; the body listed first takes the shared volume.")
                            .arg(entries[i].body->name, entries[j].body->name)
                            .arg(volume, 0, 'g', 3)
                            .arg(when),
                        entries[i].body->id);
                    continue;
                }
                add(result, Severity::Error,
                    QStringLiteral("%1 and %2 overlap by about %3 cm³%4. Reposition one body or use a Hole to remove the overlap.")
                        .arg(entries[i].body->name, entries[j].body->name)
                        .arg(volume, 0, 'g', 3)
                        .arg(when),
                    entries[i].body->id);
            }
        }
    }
    report(100, QStringLiteral("Check complete"));
    if (result.count(Severity::Error) == 0 && result.count(Severity::Warning) == 0)
        add(result, Severity::Info, QStringLiteral("No problems found. The model is ready to run."));
    return result;
}

}
