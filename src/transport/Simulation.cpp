#include "transport/Simulation.h"
#include "transport/QuasiStatic.h"
#include "transport/VarianceReduction.h"
#include "data/DoseData.h"

#include "model/Scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

#ifdef _OPENMP
#include <omp.h>
#endif

namespace keff::transport {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kFreeGasThreshold = 400.0;
constexpr double kPhotonCutoff = 1000.0;
constexpr std::size_t kMaxSecondaries = 2000000;

Vec3 rotateAnglePhi(const Vec3& u, double mu, double phi) {
    const double sinphi = std::sin(phi), cosphi = std::cos(phi);
    const double a = std::sqrt(std::fmax(0.0, 1.0 - mu * mu));
    double b = std::sqrt(std::fmax(0.0, 1.0 - u.z * u.z));
    if (b > 1e-10) {
        return {mu * u.x + a * (u.x * u.z * cosphi - u.y * sinphi) / b, mu * u.y + a * (u.y * u.z * cosphi + u.x * sinphi) / b,
                mu * u.z - a * b * cosphi};
    }
    b = std::sqrt(1.0 - u.y * u.y);
    return {mu * u.x + a * (-u.x * u.y * sinphi + u.z * cosphi) / b, mu * u.y + a * b * sinphi,
            mu * u.z - a * (u.y * u.z * sinphi + u.x * cosphi) / b};
}

Vec3 rotateAngle(const Vec3& u, double mu, std::uint64_t* seed) {
    const double phi = 2.0 * kPi * prn(seed);
    return rotateAnglePhi(u, mu, phi);
}

Vec3 isotropicDirection(std::uint64_t* seed) {
    const double mu = uniform(-1.0, 1.0, seed);
    const double phi = uniform(0.0, 2.0 * kPi, seed);
    const double s = std::sqrt(1.0 - mu * mu);
    return {mu, s * std::cos(phi), s * std::sin(phi)};
}

struct FissionSite {
    Vec3 r;
    Vec3 u;
    double energy = 0.0;
    std::uint64_t parent = 0;
    std::uint32_t progeny = 0;
};

struct Particle {
    Vec3 r;
    Vec3 u;
    double energy = 0.0;
    double weight = 1.0;
    std::uint64_t seed = 0;
    std::uint64_t urrSeed = 0;
    std::uint64_t id = 0;
    std::uint32_t progeny = 0;
    int cell = TransportModel::kBackground;
    int lastSurface = 0;
    bool alive = true;
    bool photon = false;
    int charged = 0;
    int ionZ = 0;
    int ionA = 0;
    double time = 0.0;
    double wgtBorn = 1.0;
    double wgtWwBorn = -1.0;
    double wwFactor = 0.0;
    int nSplit = 0;
};

struct MeshTally {
    TallyDef def;
    ScoreKind kind = ScoreKind::Flux;
    bool neutron = true;
    bool photon = false;
    int charged = 0;
    int n[3] = {1, 1, 1};
    Vec3 lo;
    Vec3 hi;
    double h[3] = {1, 1, 1};
    int nt = 1;
    double timeLo = 0.0;
    double timeHi = 0.0;
    double timeStep = 0.0;
    std::size_t layer = 0;
    std::size_t voxels = 0;
    int ne = 1;
    std::vector<double> edges;
    const DoseTable* dose = nullptr;
    int doseGeometry = 5;
    int component = 2;
    std::vector<const ReactionData*> reactionRx;
    std::vector<double> batch;
    std::vector<double> sum;
    std::vector<double> sumSq;
};

struct CrossAccum {
    int a = 0;
    int b = 0;
    std::vector<double> sum;
};

struct Macro {
    double total = 0.0;
    double absorption = 0.0;
    double fission = 0.0;
    double nuFission = 0.0;
};

struct ThreadData {
    std::vector<FissionSite> bank;
    std::vector<MicroXs> micro;
    std::vector<PhotonXs> photonXs;
    std::vector<Particle> stack;
    double kCollision = 0.0;
    double kAbsorption = 0.0;
    double kTracklength = 0.0;
    double leakage = 0.0;
    double leakageEnergy = 0.0;
    double depositedEnergy = 0.0;
    double reactionEnergy = 0.0;
    double bankedEnergy = 0.0;
    long long lost = 0;
    long long histories = 0;
};

struct Context {
    const TransportModel& model;
    bool eigen = true;
    double keff = 1.0;
    std::uint64_t masterSeed = 1;
    std::vector<MeshTally> tallies;
    std::vector<CrossAccum> cross;
    std::vector<const ReactionData*> captureRx;
    std::vector<const ReactionData*> heatingRx;
    bool timeResolved = false;
    double timeEnd = 0.0;
    VarianceReduction* vr = nullptr;
    std::atomic<bool> abort{false};
    QString abortReason;
    explicit Context(const TransportModel& m) : model(m) {}
};

std::uint64_t mix64(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

std::uint64_t childId(std::uint64_t parent, std::uint32_t index) { return mix64(mix64(parent) ^ (static_cast<std::uint64_t>(index) * 0xD1B54A32D192ED03ULL + 0x5851F42D4C957F2DULL)); }

constexpr double kLightSpeed = 2.99792458e10;
constexpr double kNeutronMassEv = 939.56542052e6;

double neutronSpeed(double energy) { return kLightSpeed * std::sqrt(energy * (energy + 2.0 * kNeutronMassEv)) / (energy + kNeutronMassEv); }

void scoreSegment(MeshTally& t, const Vec3& r, const Vec3& u, double d, double w, std::size_t offset = 0) {
    double t0 = 0.0, t1 = d;
    for (int i = 0; i < 3; ++i) {
        if (std::abs(u[i]) < 1e-300) {
            if (r[i] < t.lo[i] || r[i] > t.hi[i]) return;
        } else {
            double a = (t.lo[i] - r[i]) / u[i], b = (t.hi[i] - r[i]) / u[i];
            if (a > b) std::swap(a, b);
            t0 = std::max(t0, a);
            t1 = std::min(t1, b);
        }
    }
    if (t0 >= t1) return;
    const Vec3 p = r + u * t0;
    int idx[3], step[3];
    double tmax[3], tdelta[3];
    for (int i = 0; i < 3; ++i) {
        idx[i] = std::clamp(static_cast<int>(std::floor((p[i] - t.lo[i]) / t.h[i])), 0, t.n[i] - 1);
        if (u[i] > 0.0) {
            step[i] = 1;
            tmax[i] = t0 + (t.lo[i] + (idx[i] + 1) * t.h[i] - p[i]) / u[i];
            tdelta[i] = t.h[i] / u[i];
        } else if (u[i] < 0.0) {
            step[i] = -1;
            tmax[i] = t0 + (t.lo[i] + idx[i] * t.h[i] - p[i]) / u[i];
            tdelta[i] = -t.h[i] / u[i];
        } else {
            step[i] = 0;
            tmax[i] = kInf;
            tdelta[i] = kInf;
        }
    }
    double tcur = t0;
    while (tcur < t1) {
        int axis = 0;
        if (tmax[1] < tmax[axis]) axis = 1;
        if (tmax[2] < tmax[axis]) axis = 2;
        const double tn = std::min(tmax[axis], t1);
        const double len = tn - tcur;
        const std::size_t bin = (static_cast<std::size_t>(idx[0]) * static_cast<std::size_t>(t.n[1]) + static_cast<std::size_t>(idx[1])) *
                                    static_cast<std::size_t>(t.n[2]) + static_cast<std::size_t>(idx[2]);
        const double add = w * len;
        double* target = &t.batch[bin + offset];
#pragma omp atomic
        *target += add;
        tcur = tn;
        idx[axis] += step[axis];
        tmax[axis] += tdelta[axis];
        if (idx[axis] < 0 || idx[axis] >= t.n[axis]) break;
    }
}

void scorePoint(MeshTally& t, const Vec3& r, double w, std::size_t offset = 0) {
    int idx[3];
    for (int i = 0; i < 3; ++i) {
        if (r[i] < t.lo[i] || r[i] >= t.hi[i]) return;
        idx[i] = std::clamp(static_cast<int>(std::floor((r[i] - t.lo[i]) / t.h[i])), 0, t.n[i] - 1);
    }
    const std::size_t bin = (static_cast<std::size_t>(idx[0]) * static_cast<std::size_t>(t.n[1]) + static_cast<std::size_t>(idx[1])) * static_cast<std::size_t>(t.n[2]) +
                            static_cast<std::size_t>(idx[2]);
    double* target = &t.batch[bin + offset];
#pragma omp atomic
    *target += w;
}

std::size_t groupOffset(const MeshTally& t, double energy) {
    if (t.ne <= 1) return 0;
    const auto it = std::upper_bound(t.edges.begin(), t.edges.end(), energy);
    const int g = std::clamp(static_cast<int>(it - t.edges.begin()) - 1, 0, t.ne - 1);
    return static_cast<std::size_t>(g) * t.voxels;
}

void scoreSegmentAt(MeshTally& t, const Vec3& r, const Vec3& u, double d, double w, double time0, double speed, std::size_t extra) {
    if (t.nt <= 1) {
        scoreSegment(t, r, u, d, w, extra);
        return;
    }
    const double time1 = time0 + d / speed;
    if (time1 < t.timeLo || time0 >= t.timeHi) return;
    if (time1 == time0) {
        const int k = std::clamp(static_cast<int>(std::floor((time0 - t.timeLo) / t.timeStep)), 0, t.nt - 1);
        scoreSegment(t, r, u, d, w, static_cast<std::size_t>(k) * t.layer + extra);
        return;
    }
    const int k0 = std::clamp(static_cast<int>(std::floor((std::max(time0, t.timeLo) - t.timeLo) / t.timeStep)), 0, t.nt - 1);
    const int k1 = std::clamp(static_cast<int>(std::floor((std::min(time1, t.timeHi) - t.timeLo) / t.timeStep)), 0, t.nt - 1);
    for (int k = k0; k <= k1; ++k) {
        const double a = std::max(time0, t.timeLo + k * t.timeStep);
        const double b = std::min(time1, t.timeLo + (k + 1) * t.timeStep);
        if (b <= a) continue;
        scoreSegment(t, r + u * ((a - time0) * speed), u, (b - a) * speed, w, static_cast<std::size_t>(k) * t.layer + extra);
    }
}

void scoreSegmentTimed(MeshTally& t, const Vec3& r, const Vec3& u, double d, double w, double time0, double speed, double energy) {
    scoreSegmentAt(t, r, u, d, w, time0, speed, groupOffset(t, energy));
    if (t.ne > 1) scoreSegmentAt(t, r, u, d, w, time0, speed, static_cast<std::size_t>(t.ne) * t.voxels);
}

void scorePointAt(MeshTally& t, const Vec3& r, double time, double w, std::size_t extra) {
    if (t.nt <= 1) {
        scorePoint(t, r, w, extra);
        return;
    }
    if (time < t.timeLo || time >= t.timeHi) return;
    const int k = std::clamp(static_cast<int>(std::floor((time - t.timeLo) / t.timeStep)), 0, t.nt - 1);
    scorePoint(t, r, w, static_cast<std::size_t>(k) * t.layer + extra);
}

void scorePointTimed(MeshTally& t, const Vec3& r, double time, double w, double energy) {
    scorePointAt(t, r, time, w, groupOffset(t, energy));
    if (t.ne > 1) scorePointAt(t, r, time, w, static_cast<std::size_t>(t.ne) * t.voxels);
}

Macro computeMacro(const TransportMaterial& mat, Particle& p, ThreadData& td, const Context& ctx) {
    const TempSelect select{mat.kT, ctx.model.temperatureInterpolation, &p.seed};
    Macro m;
    for (std::size_t i = 0; i < mat.nuclide.size(); ++i) {
        const int index = mat.nuclide[i];
        MicroXs& micro = td.micro[static_cast<std::size_t>(index)];
        const ThermalScattering* sab = nullptr;
        double sabFraction = 0.0;
        if (!mat.thermalTable.empty() && mat.thermalTable[i] >= 0) {
            const ThermalScattering* table = ctx.model.thermalTables[static_cast<std::size_t>(mat.thermalTable[i])].get();
            if (p.energy <= table->energyMax) {
                sab = table;
                sabFraction = mat.thermalFraction[i];
            }
        }
        if (micro.lastEnergy != p.energy || micro.lastSab != sab || micro.lastSabFraction != sabFraction || micro.lastKt != mat.kT)
            ctx.model.nuclides[static_cast<std::size_t>(index)]->calculateXs(p.energy, p.urrSeed, index, sab, sabFraction, micro, &select);
        const double n = mat.density[i];
        m.total += n * micro.total;
        m.absorption += n * micro.absorption;
        m.fission += n * micro.fission;
        m.nuFission += n * micro.nuFission;
    }
    return m;
}

double microReaction(const Nuclide& nuc, const MicroXs& micro, const ReactionData& rx) {
    if (rx.mt == 2) return nuc.elasticXs(micro);
    if (rx.mt == 102 && micro.useUrr) return std::max(0.0, micro.absorption - micro.fission);
    return rx.xsAt(micro.indexGrid, micro.interpFactor, micro.indexTemp);
}

double macroReaction(const Context& ctx, const TransportMaterial& mat, const ThreadData& td, const std::vector<const ReactionData*>& rxs) {
    double sum = 0.0;
    for (std::size_t i = 0; i < mat.nuclide.size(); ++i) {
        const int index = mat.nuclide[i];
        const ReactionData* rx = rxs[static_cast<std::size_t>(index)];
        if (!rx) continue;
        const MicroXs& micro = td.micro[static_cast<std::size_t>(index)];
        sum += mat.density[i] * microReaction(*ctx.model.nuclides[static_cast<std::size_t>(index)], micro, *rx);
    }
    return sum;
}

void scoreTallies(Context& ctx, const ThreadData& td, const Particle& p, double d, const Macro& mac, const TransportMaterial& mat) {
    for (MeshTally& t : ctx.tallies) {
        if (p.photon || !t.neutron || p.energy < t.def.energyMinEv || p.energy > t.def.energyMaxEv) continue;
        double v = 0.0;
        switch (t.kind) {
        case ScoreKind::Flux: v = 1.0; break;
        case ScoreKind::Total: v = mac.total; break;
        case ScoreKind::Scatter: v = mac.total - mac.absorption; break;
        case ScoreKind::Absorption: v = mac.absorption; break;
        case ScoreKind::Fission: v = mac.fission; break;
        case ScoreKind::NuFission: v = mac.nuFission; break;
        case ScoreKind::Capture: v = macroReaction(ctx, mat, td, ctx.captureRx); break;
        case ScoreKind::Heating: v = macroReaction(ctx, mat, td, ctx.heatingRx); break;
        case ScoreKind::Dose: v = t.dose ? t.dose->coefficient(t.doseGeometry, p.energy) : 0.0; break;
        case ScoreKind::Reaction: v = macroReaction(ctx, mat, td, t.reactionRx); break;
        case ScoreKind::Current: v = p.u[t.component]; break;
        }
        if (v != 0.0) scoreSegmentTimed(t, p.r, p.u, d, p.weight * v, p.time, neutronSpeed(p.energy), p.energy);
    }
}

Vec3 sampleTargetVelocity(const Nuclide& nuc, double e, const Vec3& u, double kT, std::uint64_t* seed) {
    if (e >= kFreeGasThreshold * kT && nuc.awr > 1.0) return {};
    const double betaVn = std::sqrt(nuc.awr * e / kT);
    const double alpha = 1.0 / (1.0 + std::sqrt(kPi) * betaVn / 2.0);
    double betaVtSq, mu;
    while (true) {
        const double r1 = prn(seed), r2 = prn(seed);
        if (prn(seed) < alpha) {
            betaVtSq = -std::log(r1 * r2);
        } else {
            const double c = std::cos(kPi / 2.0 * prn(seed));
            betaVtSq = -std::log(r1) - std::log(r2) * c * c;
        }
        const double betaVt = std::sqrt(betaVtSq);
        mu = uniform(-1.0, 1.0, seed);
        const double accept = std::sqrt(betaVn * betaVn + betaVtSq - 2.0 * betaVn * betaVt * mu) / (betaVn + betaVt);
        if (prn(seed) < accept) break;
    }
    const double vt = std::sqrt(betaVtSq * kT / nuc.awr);
    return rotateAngle(u, mu, seed) * vt;
}

void elasticScatter(const Nuclide& nuc, const ReactionData& rx, const MicroXs& micro, Particle& p, const ResonanceSettings* resonance = nullptr) {
    double vel = std::sqrt(p.energy);
    Vec3 vn = p.u * vel;
    Vec3 vt;
    const double kTData = nuc.kTs[static_cast<std::size_t>(micro.indexTemp)];
    if (!micro.useUrr) {
        if (resonance && nuc.resonant) vt = sampleResonantTarget(nuc, p.energy, p.u, kTData, *resonance, &p.seed);
        else vt = sampleTargetVelocity(nuc, p.energy, p.u, kTData, &p.seed);
    }
    const Vec3 vcm = (vn + vt * nuc.awr) / (nuc.awr + 1.0);
    vn -= vcm;
    vel = vn.norm();
    double muCm;
    const auto* d = dynamic_cast<const UncorrelatedAngleEnergy*>(rx.products[0].distribution[0].get());
    if (d && !d->angle().empty()) muCm = d->angle().sample(p.energy, &p.seed);
    else muCm = uniform(-1.0, 1.0, &p.seed);
    const Vec3 ucm = vn / vel;
    vn = rotateAngle(ucm, muCm, &p.seed) * vel;
    vn += vcm;
    p.energy = vn.dot(vn);
    vel = std::sqrt(p.energy);
    p.u = vn / vel;
}

void inelasticScatter(const Nuclide& nuc, const ReactionData& rx, Particle& p, ThreadData& td) {
    const double eIn = p.energy;
    double e, mu;
    rx.products[0].sample(eIn, e, mu, &p.seed);
    if (rx.centerOfMass) {
        const double eCm = e;
        const double a = nuc.awr;
        e = eCm + (eIn + 2.0 * mu * (a + 1.0) * std::sqrt(eIn * eCm)) / ((a + 1.0) * (a + 1.0));
        mu = mu * std::sqrt(eCm / e) + 1.0 / (a + 1.0) * std::sqrt(eIn / e);
    }
    if (std::abs(mu) > 1.0) mu = std::copysign(1.0, mu);
    p.energy = e;
    p.u = rotateAngle(p.u, mu, &p.seed);
    const double yield = (*rx.products[0].yield)(eIn);
    if (std::floor(yield) == yield && yield > 0.0) {
        const int extra = static_cast<int>(std::round(yield)) - 1;
        for (int i = 0; i < extra; ++i) {
            Particle s = p;
            s.progeny = 0;
            s.id = childId(p.id, ++p.progeny);
            s.seed = initSeed(s.id, 0x5851F42D4C957F2DULL);
            s.urrSeed = initSeed(s.id, 0x14057B7EF767814FULL);
            s.lastSurface = p.lastSurface;
            td.stack.push_back(s);
        }
    } else {
        p.weight *= yield;
    }
}

void sabScatter(const ThermalScattering& sab, const MicroXs& micro, Particle& p) {
    double energyOut, mu;
    sab.sample(micro.thermalElastic, micro.thermal, p.energy, energyOut, mu, &p.seed, micro.sabTemp);
    p.energy = energyOut;
    p.u = rotateAngle(p.u, mu, &p.seed);
}

void scatter(Context& ctx, const Nuclide& nuc, const MicroXs& micro, const ThermalScattering* sab, Particle& p, ThreadData& td) {
    const double cutoff = prn(&p.seed) * (micro.total - micro.absorption);
    const double elastic = nuc.elasticXs(micro);
    if (elastic - micro.thermal > cutoff) {
        const ReactionData* rx = nuc.reaction(2);
        elasticScatter(nuc, *rx, micro, p, ctx.model.resonance.enabled ? &ctx.model.resonance : nullptr);
        return;
    }
    if (micro.useSab && sab && elastic > cutoff) {
        sabScatter(*sab, micro, p);
        return;
    }
    double prob = elastic;
    const ReactionData* chosen = nullptr;
    for (int idx : nuc.inelasticReactions) {
        const ReactionData& rx = nuc.reactions[static_cast<std::size_t>(idx)];
        prob += rx.xsAt(micro.indexGrid, micro.interpFactor, micro.indexTemp);
        chosen = &rx;
        if (prob >= cutoff) break;
    }
    (void)ctx;
    if (!chosen) {
        elasticScatter(nuc, *nuc.reaction(2), micro, p, ctx.model.resonance.enabled ? &ctx.model.resonance : nullptr);
        return;
    }
    inelasticScatter(nuc, *chosen, p, td);
}

void createFissionSites(Context& ctx, const Nuclide& nuc, const ReactionData& rx, const MicroXs& micro, Particle& p, ThreadData& td) {
    const double nuT = p.weight / ctx.keff * micro.nuFission / micro.total;
    int nu = static_cast<int>(nuT);
    if (prn(&p.seed) <= nuT - nu) ++nu;
    if (nu == 0) return;
    const double nuTotal = nuc.nu(p.energy, EmissionMode::Total);
    const double nuDelayed = nuc.nu(p.energy, EmissionMode::Delayed);
    const double beta = nuTotal > 0.0 ? nuDelayed / nuTotal : 0.0;
    for (int s = 0; s < nu; ++s) {
        int group = 0;
        if (prn(&p.seed) < beta) {
            const double xi = prn(&p.seed) * nuDelayed;
            double prob = 0.0;
            for (group = 1; group < nuc.nPrecursor; ++group) {
                prob += (*rx.products[static_cast<std::size_t>(group)].yield)(p.energy);
                if (xi < prob) break;
            }
            group = std::min(group, nuc.nPrecursor);
        }
        double delay = 0.0;
        if (group > 0 && ctx.timeResolved && !ctx.eigen) delay = -std::log(prn(&p.seed)) / rx.products[static_cast<std::size_t>(group)].decayRate;
        double e, mu;
        int attempts = 0;
        while (true) {
            rx.products[static_cast<std::size_t>(group)].sample(p.energy, e, mu, &p.seed);
            if (e < kEnergyMax) break;
            if (++attempts > 1000) {
                ctx.abort = true;
                ctx.abortReason = QStringLiteral("The fission energy distribution of %1 could not be sampled.").arg(QString::fromStdString(nuc.name));
                return;
            }
        }
        const Vec3 u = rotateAngle(p.u, mu, &p.seed);
        if (ctx.eigen) {
            td.bank.push_back({p.r, u, e, p.id, static_cast<std::uint32_t>(p.progeny++)});
        } else {
            Particle sec = p;
            sec.u = u;
            sec.energy = e;
            sec.weight = 1.0;
            sec.time = p.time + delay;
            if (group > 0 && ctx.timeResolved && sec.time > ctx.timeEnd) continue;
            sec.id = childId(p.id, ++p.progeny);
            sec.seed = initSeed(sec.id, 0x5851F42D4C957F2DULL);
            sec.urrSeed = initSeed(sec.id, 0x14057B7EF767814FULL);
            sec.progeny = 0;
            sec.lastSurface = 0;
            td.stack.push_back(sec);
        }
    }
}

void windowAction(Context& ctx, Particle& p, ThreadData& td, const WeightWindow& ww) {
    const WeightWindowAction a = applyWeightWindow(*ctx.vr, p, ww, &p.seed, 10000000);
    if (a.weight <= 0.0) {
        p.weight = 0.0;
        p.alive = false;
        return;
    }
    for (int i = 1; i < a.copies; ++i) {
        Particle sec = p;
        sec.weight = a.weight;
        sec.id = childId(p.id, ++p.progeny);
        sec.seed = initSeed(sec.id, 0x5851F42D4C957F2DULL);
        sec.urrSeed = initSeed(sec.id, 0x14057B7EF767814FULL);
        sec.progeny = 0;
        td.stack.push_back(sec);
    }
    p.weight = a.weight;
}

void vrCollision(Context& ctx, Particle& p, ThreadData& td) {
    const VarianceReduction& vr = *ctx.vr;
    WeightWindow ww;
    const bool found = vr.windows() && vr.lookup(p.r, p.energy, &ww);
    if (found) {
        if (vr.settings().checkpointCollision) windowAction(ctx, p, td, ww);
        return;
    }
    if (vr.survival() && p.weight < vr.settings().weightCutoff) {
        VarianceReduction::roulette(&p.weight, vr.settings().weightSurvive, &p.seed);
        if (p.weight <= 0.0) p.alive = false;
    }
}

void vrSurface(Context& ctx, Particle& p, ThreadData& td) {
    if (!p.alive || p.energy <= 0.0) return;
    WeightWindow ww;
    if (ctx.vr->lookup(p.r, p.energy, &ww) && ww.valid()) {
        windowAction(ctx, p, td, ww);
        return;
    }
    if (p.wgtWwBorn == -1.0) p.wgtWwBorn = 1.0;
}

void vrBirth(Context& ctx, Particle& p, ThreadData& td) {
    WeightWindow ww;
    if (ctx.vr->lookup(p.r, p.energy, &ww) && ww.valid()) {
        windowAction(ctx, p, td, ww);
        return;
    }
    p.wgtWwBorn = 1.0;
}

void sampleSecondaryPhotons(Context& ctx, const Nuclide& nuc, const MicroXs& micro, Particle& p, ThreadData& td) {
    const double yT = micro.photonProd / micro.total;
    int y = static_cast<int>(yT);
    if (prn(&p.seed) <= yT - y) ++y;
    for (int i = 0; i < y; ++i) {
        int iRx = 0, iProduct = 0;
        nuc.samplePhotonProduct(micro, p.energy, &p.seed, &iRx, &iProduct);
        const ReactionData& rx = nuc.reactions[static_cast<std::size_t>(iRx)];
        double energy, mu;
        rx.products[static_cast<std::size_t>(iProduct)].sample(p.energy, energy, mu, &p.seed);
        const Vec3 u = rotateAngle(p.u, mu, &p.seed);
        if (energy < kPhotonCutoff) continue;
        double weight = p.weight;
        if (ctx.eigen && !isFissionMt(rx.mt)) weight *= ctx.keff;
        Particle s = p;
        s.u = u;
        s.energy = energy;
        s.weight = weight;
        s.wgtBorn = weight;
        s.progeny = 0;
        s.id = childId(p.id, ++p.progeny);
        s.seed = initSeed(s.id, 0x5851F42D4C957F2DULL);
        s.urrSeed = initSeed(s.id, 0x14057B7EF767814FULL);
        s.photon = true;
        s.alive = true;
        td.stack.push_back(s);
    }
}

void collide(Context& ctx, const TransportMaterial& mat, const Macro& mac, Particle& p, ThreadData& td) {
    const double eLast = p.energy;
    td.kCollision += p.weight * mac.nuFission / mac.total;
    const double cutoff = prn(&p.seed) * mac.total;
    double prob = 0.0;
    std::size_t chosen = mat.nuclide.size() - 1;
    for (std::size_t i = 0; i < mat.nuclide.size(); ++i) {
        prob += mat.density[i] * td.micro[static_cast<std::size_t>(mat.nuclide[i])].total;
        if (prob >= cutoff) {
            chosen = i;
            break;
        }
    }
    const int index = mat.nuclide[chosen];
    const Nuclide& nuc = *ctx.model.nuclides[static_cast<std::size_t>(index)];
    const MicroXs micro = td.micro[static_cast<std::size_t>(index)];

    if (nuc.fissionable && micro.fission > 0.0) {
        const ReactionData* rx = &nuc.reactions[static_cast<std::size_t>(nuc.fissionReactions[0])];
        if (!micro.useUrr && nuc.hasPartialFission) {
            const double c = prn(&p.seed) * micro.fission;
            double sum = 0.0;
            for (int idx : nuc.fissionReactions) {
                const ReactionData& cand = nuc.reactions[static_cast<std::size_t>(idx)];
                sum += cand.xsAt(micro.indexGrid, micro.interpFactor, micro.indexTemp);
                if (sum > c) {
                    rx = &cand;
                    break;
                }
            }
        }
        createFissionSites(ctx, nuc, *rx, micro, p, td);
    }
    if (ctx.model.neutronPhotons && micro.photonProd > 0.0) sampleSecondaryPhotons(ctx, nuc, micro, p, td);
    if (micro.absorption > 0.0) {
        if (ctx.vr && ctx.vr->survival()) {
            const double absorbed = p.weight * micro.absorption / micro.total;
            p.weight -= absorbed;
            if (ctx.eigen) td.kAbsorption += absorbed * micro.nuFission / micro.absorption;
        } else if (micro.absorption > prn(&p.seed) * micro.total) {
            if (ctx.eigen) td.kAbsorption += p.weight * micro.nuFission / micro.absorption;
            p.alive = false;
            return;
        }
    }
    const ThermalScattering* sab = nullptr;
    if (micro.useSab) sab = ctx.model.thermalTables[static_cast<std::size_t>(mat.thermalTable[chosen])].get();
    scatter(ctx, nuc, micro, sab, p, td);
    if (p.energy != eLast) p.urrSeed = futureSeed(ctx.model.nuclides.size(), p.urrSeed);
    if (p.energy >= kEnergyMax || p.energy <= 0.0) p.alive = false;
    if (p.alive && ctx.vr) vrCollision(ctx, p, td);
}

struct PhotonMacro {
    double coherent = 0.0;
    double incoherent = 0.0;
    double photoelectric = 0.0;
    double pair = 0.0;
    double total = 0.0;
};

PhotonMacro computePhotonMacro(const TransportMaterial& mat, const Particle& p, ThreadData& td, const Context& ctx) {
    PhotonMacro m;
    for (std::size_t i = 0; i < mat.nuclide.size(); ++i) {
        const int el = mat.element[i];
        PhotonXs& xs = td.photonXs[static_cast<std::size_t>(el)];
        if (xs.lastEnergy != p.energy) ctx.model.elements[static_cast<std::size_t>(el)]->calculateXs(p.energy, xs);
        const double n = mat.density[i];
        m.coherent += n * xs.coherent;
        m.incoherent += n * xs.incoherent;
        m.photoelectric += n * xs.photoelectric;
        m.pair += n * xs.pairProduction;
        m.total += n * xs.total;
    }
    return m;
}

void scorePhotonTallies(Context& ctx, const Particle& p, double d, const PhotonMacro& mac) {
    for (MeshTally& t : ctx.tallies) {
        if (!t.photon || p.energy < t.def.energyMinEv || p.energy > t.def.energyMaxEv) continue;
        double v = 0.0;
        switch (t.kind) {
        case ScoreKind::Flux: v = 1.0; break;
        case ScoreKind::Total: v = mac.total; break;
        case ScoreKind::Scatter: v = mac.coherent + mac.incoherent; break;
        case ScoreKind::Absorption: v = mac.photoelectric + mac.pair; break;
        case ScoreKind::Dose: v = t.dose ? t.dose->coefficient(t.doseGeometry, p.energy) : 0.0; break;
        case ScoreKind::Current: v = p.u[t.component]; break;
        default: break;
        }
        if (v != 0.0) scoreSegmentTimed(t, p.r, p.u, d, p.weight * v, p.time, kLightSpeed, p.energy);
    }
}

void bankPhoton(Particle& p, const Vec3& u, double energy, ThreadData& td) {
    if (energy < kPhotonCutoff) return;
    td.bankedEnergy += energy * p.weight;
    Particle s = p;
    s.u = u;
    s.energy = energy;
    s.progeny = 0;
    s.id = childId(p.id, ++p.progeny);
    s.seed = initSeed(s.id, 0x5851F42D4C957F2DULL);
    s.urrSeed = initSeed(s.id, 0x14057B7EF767814FULL);
    s.lastSurface = p.lastSurface;
    s.photon = true;
    s.charged = 0;
    s.alive = true;
    td.stack.push_back(s);
}

void bankReactionProduct(Particle& p, const Vec3& u, charged::ReactionSpecies species, double energy, ThreadData& td) {
    Particle s = p;
    s.u = u;
    s.energy = energy;
    s.progeny = 0;
    s.id = childId(p.id, ++p.progeny);
    s.seed = initSeed(s.id, 0x5851F42D4C957F2DULL);
    s.urrSeed = initSeed(s.id, 0x14057B7EF767814FULL);
    s.lastSurface = 0;
    s.photon = false;
    s.alive = true;
    s.charged = 0;
    switch (species) {
    case charged::ReactionSpecies::Neutron:
        break;
    case charged::ReactionSpecies::Proton:
        s.charged = 3;
        s.ionZ = 1;
        s.ionA = 1;
        break;
    case charged::ReactionSpecies::Deuteron:
        s.charged = 5;
        s.ionZ = 1;
        s.ionA = 2;
        break;
    case charged::ReactionSpecies::Triton:
        s.charged = 5;
        s.ionZ = 1;
        s.ionA = 3;
        break;
    case charged::ReactionSpecies::Helium3:
        s.charged = 5;
        s.ionZ = 2;
        s.ionA = 3;
        break;
    case charged::ReactionSpecies::Gamma:
        break;
    case charged::ReactionSpecies::Alpha:
        s.charged = 4;
        s.ionZ = 2;
        s.ionA = 4;
        break;
    }
    td.stack.push_back(s);
}

void bankCharged(Particle& p, const Vec3& u, double energy, bool positron, ThreadData& td) {
    td.bankedEnergy += energy * p.weight;
    Particle s = p;
    s.u = u;
    s.energy = energy;
    s.progeny = 0;
    s.id = childId(p.id, ++p.progeny);
    s.seed = initSeed(s.id, 0x5851F42D4C957F2DULL);
    s.urrSeed = initSeed(s.id, 0x14057B7EF767814FULL);
    s.photon = false;
    s.charged = positron ? 2 : 1;
    s.alive = true;
    td.stack.push_back(s);
}

void processCharged(const Context& ctx, const TransportMaterial& mat, Particle& p, const Vec3& u, double energy, bool positron, ThreadData& td) {
    if (ctx.model.transportElectrons && mat.charged && energy > mat.charged->lowEnergy) {
        bankCharged(p, u, energy, positron, td);
        return;
    }
    if (ctx.model.bremsstrahlung && mat.ttb) {
        std::vector<double> emitted;
        thickTargetBremsstrahlung(*mat.ttb, ctx.model.bremsGrid, positron, energy, kPhotonCutoff, &p.seed, emitted);
        for (double w : emitted) bankPhoton(p, u, w, td);
    }
    if (positron) {
        const Vec3 v = isotropicDirection(&p.seed);
        bankPhoton(p, v, kMassElectronEv, td);
        bankPhoton(p, v * -1.0, kMassElectronEv, td);
    }
}

void releaseRelaxation(const Context& ctx, const TransportMaterial& mat, const PhotonInteraction& el, int shell, Particle& p, ThreadData& td) {
    std::vector<RelaxationEvent> events;
    el.atomicRelaxation(shell, p.energy, kPhotonCutoff, &p.seed, events);
    for (const RelaxationEvent& e : events) {
        const Vec3 u = isotropicDirection(&p.seed);
        if (e.auger) processCharged(ctx, mat, p, u, e.energy, false, td);
        else bankPhoton(p, u, e.energy, td);
    }
}

void collidePhotonEvent(Context& ctx, const TransportMaterial& mat, const PhotonMacro& mac, Particle& p, ThreadData& td) {
    if (p.energy < kPhotonCutoff) {
        p.alive = false;
        return;
    }
    const double pick = prn(&p.seed) * mac.total;
    double acc = 0.0;
    std::size_t chosen = mat.nuclide.size() - 1;
    for (std::size_t i = 0; i < mat.nuclide.size(); ++i) {
        acc += mat.density[i] * td.photonXs[static_cast<std::size_t>(mat.element[i])].total;
        if (acc > pick) {
            chosen = i;
            break;
        }
    }
    const int elementIndex = mat.element[chosen];
    const PhotonInteraction& el = *ctx.model.elements[static_cast<std::size_t>(elementIndex)];
    const PhotonXs micro = td.photonXs[static_cast<std::size_t>(elementIndex)];
    const double alpha = p.energy / kMassElectronEv;
    const double cutoff = prn(&p.seed) * micro.total;
    double prob = micro.coherent;
    if (prob > cutoff) {
        const double mu = el.rayleighScatter(alpha, &p.seed);
        p.u = rotateAngle(p.u, mu, &p.seed);
        return;
    }
    prob += micro.incoherent;
    if (prob > cutoff) {
        double alphaOut, mu;
        int shell;
        el.comptonScatter(alpha, true, alphaOut, mu, shell, &p.seed);
        const double eb = shell == -1 ? 0.0 : el.comptonBindingEnergy(shell);
        double phi = uniform(0.0, 2.0 * 3.14159265358979323846, &p.seed);
        const double electronEnergy = (alpha - alphaOut) * kMassElectronEv - eb;
        if (electronEnergy >= 0.0) {
            const double muElectron = (alpha - alphaOut * mu) / std::sqrt(alpha * alpha + alphaOut * alphaOut - 2.0 * alpha * alphaOut * mu);
            processCharged(ctx, mat, p, rotateAnglePhi(p.u, muElectron, phi), electronEnergy, false, td);
        }
        if (el.hasAtomicRelaxation() && shell >= 0 && el.subshellForComptonShell(shell) >= 0) releaseRelaxation(ctx, mat, el, el.subshellForComptonShell(shell), p, td);
        phi += 3.14159265358979323846;
        p.energy = alphaOut * kMassElectronEv;
        p.u = rotateAnglePhi(p.u, mu, phi);
        return;
    }
    const double afterPe = prob + micro.photoelectric;
    if (afterPe > cutoff) {
        const int shell = el.samplePhotoelectricShell(micro, cutoff - prob);
        if (shell >= 0) {
            const double binding = el.hasAtomicRelaxation() ? el.shellBindingEnergy(shell) : el.comptonBindingEnergy(shell);
            const double electronEnergy = p.energy - binding;
            double muPe;
            while (true) {
                const double r = prn(&p.seed);
                if (4.0 * (1.0 - r) * r >= prn(&p.seed)) {
                    const double relVel = std::sqrt(electronEnergy * (electronEnergy + 2.0 * kMassElectronEv)) / (electronEnergy + kMassElectronEv);
                    muPe = (2.0 * r + relVel - 1.0) / (2.0 * relVel * r - relVel + 1.0);
                    break;
                }
            }
            const double phiPe = uniform(0.0, 2.0 * 3.14159265358979323846, &p.seed);
            const double sinPe = std::sqrt(std::fmax(0.0, 1.0 - muPe * muPe));
            const Vec3 uPe{muPe, sinPe * std::cos(phiPe), sinPe * std::sin(phiPe)};
            processCharged(ctx, mat, p, uPe, electronEnergy, false, td);
            releaseRelaxation(ctx, mat, el, shell, p, td);
            p.alive = false;
            return;
        }
    }
    prob = afterPe + micro.pairProduction;
    if (prob > cutoff) {
        double eElectron, ePositron, muElectron, muPositron;
        el.pairProduction(alpha, eElectron, ePositron, muElectron, muPositron, &p.seed);
        processCharged(ctx, mat, p, rotateAngle(p.u, muElectron, &p.seed), eElectron, false, td);
        processCharged(ctx, mat, p, rotateAngle(p.u, muPositron, &p.seed), ePositron, true, td);
        p.alive = false;
    }
}

void collidePhoton(Context& ctx, const TransportMaterial& mat, const PhotonMacro& mac, Particle& p, ThreadData& td) {
    const double energyIn = p.energy;
    const Vec3 where = p.r;
    td.bankedEnergy = 0.0;
    collidePhotonEvent(ctx, mat, mac, p, td);
    const double out = p.alive ? p.energy * p.weight : 0.0;
    const double deposit = energyIn * p.weight - out - td.bankedEnergy;
    if (deposit == 0.0) return;
    td.depositedEnergy += deposit;
    for (MeshTally& t : ctx.tallies) {
        if (!t.photon || t.kind != ScoreKind::Heating || energyIn < t.def.energyMinEv || energyIn > t.def.energyMaxEv) continue;
        scorePointTimed(t, where, p.time, deposit, energyIn);
    }
}

void trackPhoton(Context& ctx, Particle p, ThreadData& td) {
    for (PhotonXs& x : td.photonXs) x.lastEnergy = -1.0;
    const TransportModel& model = ctx.model;
    int step = model.stepOf(p.time);
    p.cell = model.findCell(p.r, p.u, 0, step);
    if (p.cell == TransportModel::kOutside) {
        td.leakage += p.weight;
        td.leakageEnergy += p.weight * p.energy;
        return;
    }
    p.lastSurface = 0;
    if (ctx.vr && ctx.vr->windows() && p.wgtWwBorn == -1.0) vrBirth(ctx, p, td);
    while (p.alive) {
        const int matIndex = model.materialOf(p.cell);
        const TransportMaterial& mat = model.materials[static_cast<std::size_t>(matIndex)];
        const PhotonMacro mac = computePhotonMacro(mat, p, td, ctx);
        const double dCollision = mac.total > 0.0 ? -std::log(prn(&p.seed)) / mac.total : kInf;
        int hit = 0;
        const double dBoundary = model.distanceToBoundary(p.cell, p.r, p.u, p.lastSurface, &hit, step);
        const bool stepEdge = model.geometryMoves() && step < model.motionSteps - 1;
        const double dTime = stepEdge ? std::max(0.0, model.stepEnd(step) - p.time) * kLightSpeed : kInf;
        const double d = std::min({dCollision, dBoundary, dTime});
        if (!(d < kInf)) {
            ++td.lost;
            return;
        }
        if (ctx.vr && ctx.vr->generating()) ctx.vr->score(p.r, p.u, d, p.weight, p.energy);
        if (!ctx.tallies.empty()) scorePhotonTallies(ctx, p, d, mac);
        p.time += d / kLightSpeed;
        if (ctx.timeResolved && p.time > ctx.timeEnd) return;
        if (dTime < dCollision && dTime < dBoundary) {
            p.r += p.u * dTime;
            p.time = model.stepEnd(step);
            ++step;
            p.lastSurface = 0;
            p.cell = model.findCell(p.r, p.u, 0, step);
            if (p.cell == TransportModel::kOutside) {
                td.leakage += p.weight;
                td.leakageEnergy += p.weight * p.energy;
                return;
            }
            continue;
        }
        if (dBoundary <= dCollision) {
            p.r += p.u * dBoundary;
            if (hit == -1) {
                td.leakage += p.weight;
        td.leakageEnergy += p.weight * p.energy;
                return;
            }
            p.lastSurface = hit;
            const int next = model.findCell(p.r, p.u, hit, step);
            if (next == TransportModel::kOutside) {
                td.leakage += p.weight;
        td.leakageEnergy += p.weight * p.energy;
                return;
            }
            p.cell = next;
            if (ctx.vr && ctx.vr->windows() && ctx.vr->settings().checkpointSurface) {
                vrSurface(ctx, p, td);
                if (!p.alive) return;
            }
        } else {
            p.r += p.u * dCollision;
            p.lastSurface = 0;
            if (mac.total <= 0.0) continue;
            collidePhoton(ctx, mat, mac, p, td);
            if (p.alive && ctx.vr && ctx.vr->windows()) vrCollision(ctx, p, td);
        }
    }
}

void trackCharged(Context& ctx, Particle p, ThreadData& td) {
    const TransportModel& model = ctx.model;
    int step = model.stepOf(p.time);
    p.cell = model.findCell(p.r, p.u, 0, step);
    auto leave = [&]() {
        td.leakage += p.weight;
        td.leakageEnergy += p.weight * p.energy;
    };
    if (p.cell == TransportModel::kOutside) {
        leave();
        return;
    }
    p.lastSurface = 0;
    std::vector<charged::ChargedSecondary> sec;
    const bool positron = p.charged == 2;
    const int family = p.charged == 2 ? 1 : p.charged;
    while (p.energy > 0.0 && !ctx.abort.load()) {
        const TransportMaterial& mat = model.materials[static_cast<std::size_t>(model.materialOf(p.cell))];
        if (family == 1 ? !mat.charged : !mat.ions) {
            td.depositedEnergy += p.energy * p.weight;
            return;
        }
        int hit = 0;
        const double dBoundary = model.distanceToBoundary(p.cell, p.r, p.u, p.lastSurface, &hit, step);
        if (!(dBoundary < kInf)) {
            ++td.lost;
            return;
        }
        const Vec3 r0 = p.r;
        const Vec3 u0 = p.u;
        const double e0 = p.energy;
        sec.clear();
        const bool canReact = (p.charged == 3 || p.charged == 4) && mat.reactions;
        const double sigmaReaction = canReact ? charged::reactionMacroscopic(*mat.reactions, p.charged == 4, p.energy) : 0.0;
        const double dReaction = sigmaReaction > 0.0 ? -std::log(std::max(prn(&p.seed), 1.0e-300)) / sigmaReaction : kInf;
        charged::ChargedStep s;
        if (family == 1) s = charged::electronStep(*mat.charged, positron, p.energy, p.r, p.u, dBoundary, &p.seed, sec);
        else s = charged::ionStep(*mat.ions, p.ionZ, charged::ionMass(p.ionZ, p.ionA), p.energy, p.r, p.u, std::min(dBoundary, dReaction), &p.seed);
        td.depositedEnergy += s.deposit * p.weight;
        for (MeshTally& t : ctx.tallies) {
            if (t.charged != family || e0 < t.def.energyMinEv || e0 > t.def.energyMaxEv) continue;
            if (t.kind == ScoreKind::Heating && s.deposit > 0.0) scorePointTimed(t, (r0 + p.r) * 0.5, p.time, s.deposit * p.weight, e0);
            if (t.kind == ScoreKind::Flux && s.length > 0.0) scoreSegmentTimed(t, r0, u0, s.length, p.weight, p.time, kLightSpeed, e0);
        }
        for (const charged::ChargedSecondary& c : sec) {
            if (c.kind == charged::ChargedSecondary::Kind::Photon) bankPhoton(p, c.u, c.energy, td);
            else bankCharged(p, c.u, c.energy, c.kind == charged::ChargedSecondary::Kind::Positron, td);
        }
        if (s.annihilatedAtRest) {
            const Vec3 v = isotropicDirection(&p.seed);
            bankPhoton(p, v, kMassElectronEv, td);
            bankPhoton(p, v * -1.0, kMassElectronEv, td);
        }
        if (s.stopped) return;
        if (family != 1 && dReaction < dBoundary && s.length >= dReaction) {
            const charged::ReactionOutcome rx = charged::sampleReaction(*mat.reactions, p.charged == 4, p.energy, p.u, &p.seed);
            const double inEnergy = p.energy;
            td.depositedEnergy += rx.deposit * p.weight;
            td.reactionEnergy += rx.q * p.weight;
            for (MeshTally& t : ctx.tallies)
                if (t.charged == family && t.kind == ScoreKind::Heating && rx.deposit > 0.0 && inEnergy >= t.def.energyMinEv && inEnergy <= t.def.energyMaxEv) scorePointTimed(t, p.r, p.time, rx.deposit * p.weight, inEnergy);
            for (const charged::Ejectile& e : rx.ejectiles) {
                if (e.species == charged::ReactionSpecies::Gamma) bankPhoton(p, e.u, e.energy, td);
                else bankReactionProduct(p, e.u, e.species, e.energy, td);
            }
            return;
        }
        if (!s.discrete && s.length >= dBoundary) {
            if (hit == -1) {
                leave();
                return;
            }
            p.lastSurface = hit;
            const int next = model.findCell(p.r, p.u, hit, step);
            if (next == TransportModel::kOutside) {
                leave();
                return;
            }
            p.cell = next;
        } else {
            p.lastSurface = 0;
        }
    }
}

void track(Context& ctx, Particle p, ThreadData& td) {
    if (p.photon) {
        trackPhoton(ctx, p, td);
        return;
    }
    for (MicroXs& m : td.micro) m.lastEnergy = -1.0;
    const TransportModel& model = ctx.model;
    int step = model.stepOf(p.time);
    p.cell = model.findCell(p.r, p.u, 0, step);
    if (p.cell == TransportModel::kOutside) {
        td.leakage += p.weight;
        return;
    }
    p.lastSurface = 0;
    if (ctx.vr && ctx.vr->windows() && p.wgtWwBorn == -1.0) vrBirth(ctx, p, td);
    while (p.alive) {
        const int matIndex = model.materialOf(p.cell);
        const TransportMaterial& mat = model.materials[static_cast<std::size_t>(matIndex)];
        const Macro mac = computeMacro(mat, p, td, ctx);
        const double dCollision = mac.total > 0.0 ? -std::log(prn(&p.seed)) / mac.total : kInf;
        int hit = 0;
        const double dBoundary = model.distanceToBoundary(p.cell, p.r, p.u, p.lastSurface, &hit, step);
        const bool stepEdge = model.geometryMoves() && step < model.motionSteps - 1;
        const double dTime = stepEdge ? std::max(0.0, model.stepEnd(step) - p.time) * neutronSpeed(p.energy) : kInf;
        const double d = std::min({dCollision, dBoundary, dTime});
        if (!(d < kInf)) {
            ++td.lost;
            return;
        }
        if (ctx.eigen) td.kTracklength += p.weight * d * mac.nuFission;
        if (ctx.vr && ctx.vr->generating()) ctx.vr->score(p.r, p.u, d, p.weight, p.energy);
        if (!ctx.tallies.empty()) scoreTallies(ctx, td, p, d, mac, mat);
        p.time += d / neutronSpeed(p.energy);
        if (ctx.timeResolved && p.time > ctx.timeEnd) return;
        if (dTime < dCollision && dTime < dBoundary) {
            p.r += p.u * dTime;
            p.time = model.stepEnd(step);
            ++step;
            p.lastSurface = 0;
            p.cell = model.findCell(p.r, p.u, 0, step);
            if (p.cell == TransportModel::kOutside) {
                td.leakage += p.weight;
                return;
            }
            continue;
        }
        if (dBoundary <= dCollision) {
            p.r += p.u * dBoundary;
            if (hit == -1) {
                td.leakage += p.weight;
                return;
            }
            p.lastSurface = hit;
            const int next = model.findCell(p.r, p.u, hit, step);
            if (next == TransportModel::kOutside) {
                td.leakage += p.weight;
                return;
            }
            p.cell = next;
            if (ctx.vr && ctx.vr->windows() && ctx.vr->settings().checkpointSurface) {
                vrSurface(ctx, p, td);
                if (!p.alive) return;
            }
        } else {
            p.r += p.u * dCollision;
            p.lastSurface = 0;
            if (mac.total <= 0.0) continue;
            collide(ctx, mat, mac, p, td);
        }
    }
}

void runHistory(Context& ctx, const Particle& start, ThreadData& td) {
    td.stack.clear();
    td.stack.push_back(start);
    ++td.histories;
    while (!td.stack.empty() && !ctx.abort.load()) {
        Particle p = td.stack.back();
        td.stack.pop_back();
        if (p.charged) trackCharged(ctx, p, td);
        else track(ctx, p, td);
        if (td.stack.size() > kMaxSecondaries) {
            ctx.abort = true;
            ctx.abortReason = QStringLiteral("The secondary particle population is growing without bound. The system is probably supercritical.");
        }
    }
}

double sampleSpectrum(const TransportModel& model, const SourceSpec& s, std::uint64_t* seed) {
    const SourceDef& d = s.def;
    switch (d.spectrum) {
    case SpectrumType::Monoenergetic: return d.energyMeV * 1e6;
    case SpectrumType::Discrete: {
        double total = 0.0;
        for (const SpectrumLine& l : d.lines) total += l.probability;
        double c = prn(seed) * total, sum = 0.0;
        for (const SpectrumLine& l : d.lines) {
            sum += l.probability;
            if (c <= sum) return l.energyMeV * 1e6;
        }
        return d.lines.back().energyMeV * 1e6;
    }
    case SpectrumType::Watt:
        while (true) {
            const double e = wattSpectrum(d.wattA * 1e6, d.wattB * 1e-6, seed);
            if (e < kEnergyMax) return e;
        }
    case SpectrumType::Thermal: return maxwellSpectrum(kBoltzmannEv * d.temperatureK, seed);
    case SpectrumType::Fission: {
        const Nuclide& nuc = *model.nuclides[static_cast<std::size_t>(s.spectrumNuclide)];
        if (!nuc.fissionable) return 2.0e6;
        const ReactionData& rx = nuc.reactions[static_cast<std::size_t>(nuc.fissionReactions[0])];
        for (int attempt = 0; attempt < 1000; ++attempt) {
            double e, mu;
            rx.products[0].sample(0.0253, e, mu, seed);
            if (e < kEnergyMax) return e;
        }
        return 2.0e6;
    }
    default: return 1.0e6;
    }
}

Vec3 perpendicular(const Vec3& axis, double angle) {
    const Vec3 helper = std::abs(axis.z) < 0.9 ? Vec3{0, 0, 1} : Vec3{1, 0, 0};
    const Vec3 e1 = axis.cross(helper).normalized();
    const Vec3 e2 = axis.cross(e1);
    return e1 * std::cos(angle) + e2 * std::sin(angle);
}

struct SourceClock {
    bool timeResolved = false;
    double start = 0.0;
    double end = 0.0;
};

Particle sampleFixedSource(const TransportModel& model, const std::vector<double>& cumulative, const SourceClock& clock, std::uint64_t* seed) {
    Particle p;
    const double pick = prn(seed) * cumulative.back();
    std::size_t index = static_cast<std::size_t>(std::lower_bound(cumulative.begin(), cumulative.end(), pick) - cumulative.begin());
    index = std::min(index, model.sources.size() - 1);
    const SourceSpec& s = model.sources[index];
    if (clock.timeResolved) {
        const double a = s.def.timed ? s.def.startTime : clock.start;
        const double b = s.def.timed ? s.def.stopTime : clock.end;
        p.time = s.emission >= 0 ? model.emission[static_cast<std::size_t>(s.emission)].sampleTime(prn(seed)) : (b > a ? uniform(a, b, seed) : a);
    }
    const int step = model.stepOf(p.time);
    Vec3 sourcePosition = s.position;
    Vec3 axis = s.def.direction.normalized();
    if (!s.motions.isEmpty() && model.motionSteps > 0) {
        const Affine pose = scene::motionAffine(s.motions, p.time);
        sourcePosition = pose.apply(s.position);
        axis = pose.applyDirection(axis).normalized();
    }
    switch (s.kind) {
    case SourceSpec::Kind::Volume: {
        const TransportCell& c = model.cellsAt(step)[static_cast<std::size_t>(s.cell)];
        for (int tries = 0; tries < 100000; ++tries) {
            const Vec3 r{uniform(c.box.lo.x, c.box.hi.x, seed), uniform(c.box.lo.y, c.box.hi.y, seed), uniform(c.box.lo.z, c.box.hi.z, seed)};
            if (c.region.contains(r)) {
                p.r = r;
                break;
            }
        }
        break;
    }
    case SourceSpec::Kind::Point: p.r = sourcePosition; break;
    case SourceSpec::Kind::Beam: {
        p.r = sourcePosition;
        if (s.def.beamRadius > 0.0) {
            const double rad = s.def.beamRadius * std::sqrt(prn(seed));
            p.r += perpendicular(axis, 2.0 * kPi * prn(seed)) * rad;
        }
        break;
    }
    }
    if (s.kind == SourceSpec::Kind::Beam) {
        p.u = axis;
    } else {
        switch (s.def.angle) {
        case AngleType::Isotropic: p.u = isotropicDirection(seed); break;
        case AngleType::Monodirectional: p.u = axis; break;
        case AngleType::Cone: {
            const double cosMax = std::cos(radians(s.def.coneHalfAngle));
            p.u = rotateAngle(axis, uniform(cosMax, 1.0, seed), seed);
            break;
        }
        case AngleType::Cosine: p.u = rotateAngle(axis, std::sqrt(prn(seed)), seed); break;
        }
    }
    p.energy = s.emission >= 0 ? model.emission[static_cast<std::size_t>(s.emission)].sampleEnergy(p.time, seed) : sampleSpectrum(model, s, seed);
    p.photon = s.def.particle == ParticleType::Photon;
    p.charged = 0;
    if (s.def.particle == ParticleType::Electron) p.charged = 1;
    if (s.def.particle == ParticleType::Proton) {
        p.charged = 3;
        p.ionZ = 1;
        p.ionA = 1;
    }
    if (s.def.particle == ParticleType::Alpha) {
        p.charged = 4;
        p.ionZ = 2;
        p.ionA = 4;
    }
    if (s.def.particle == ParticleType::HeavyIon) {
        p.charged = 5;
        p.ionZ = s.def.heavyIonZ;
        p.ionA = s.def.heavyIonA;
    }
    return p;
}

Particle sampleInitialFissionSource(const TransportModel& model, std::uint64_t* seed) {
    Particle p;
    const Aabb& box = model.fissionBox;
    for (int tries = 0; tries < 1000000; ++tries) {
        const Vec3 r{uniform(box.lo.x, box.hi.x, seed), uniform(box.lo.y, box.hi.y, seed), uniform(box.lo.z, box.hi.z, seed)};
        for (std::size_t c = 0; c < model.cells.size(); ++c) {
            if (!model.materials[static_cast<std::size_t>(model.cells[c].material)].fissionable) continue;
            if (model.pointInCell(static_cast<int>(c), r)) {
                p.r = r;
                p.u = isotropicDirection(seed);
                p.energy = wattSpectrum(0.988e6, 2.249e-6, seed);
                if (p.energy >= kEnergyMax) p.energy = 2.0e6;
                return p;
            }
        }
    }
    return p;
}

struct EntropyMesh {
    Aabb box;
    int n[3] = {1, 1, 1};
    double h[3] = {1, 1, 1};
};

EntropyMesh makeEntropyMesh(const Aabb& box, long long particles) {
    EntropyMesh m;
    m.box = box;
    const Vec3 size = box.size();
    const double volume = std::max(size.x, 1e-6) * std::max(size.y, 1e-6) * std::max(size.z, 1e-6);
    const double target = std::max(1.0, static_cast<double>(particles) / 20.0);
    const double edge = std::cbrt(volume / target);
    for (int i = 0; i < 3; ++i) {
        m.n[i] = std::clamp(static_cast<int>(std::round(size[i] / edge)), 1, 64);
        m.h[i] = std::max(size[i], 1e-9) / m.n[i];
    }
    return m;
}

double shannonEntropy(const EntropyMesh& mesh, const std::vector<FissionSite>& sites) {
    std::vector<double> counts(static_cast<std::size_t>(mesh.n[0]) * static_cast<std::size_t>(mesh.n[1]) * static_cast<std::size_t>(mesh.n[2]), 0.0);
    double total = 0.0;
    for (const FissionSite& s : sites) {
        int idx[3];
        bool inside = true;
        for (int i = 0; i < 3; ++i) {
            idx[i] = static_cast<int>(std::floor((s.r[i] - mesh.box.lo[i]) / mesh.h[i]));
            if (idx[i] < 0 || idx[i] >= mesh.n[i]) inside = false;
        }
        if (!inside) continue;
        counts[(static_cast<std::size_t>(idx[0]) * static_cast<std::size_t>(mesh.n[1]) + static_cast<std::size_t>(idx[1])) * static_cast<std::size_t>(mesh.n[2]) +
               static_cast<std::size_t>(idx[2])] += 1.0;
        total += 1.0;
    }
    double h = 0.0;
    for (double c : counts)
        if (c > 0.0) h -= (c / total) * std::log2(c / total);
    return h;
}

Estimate meanOf(const std::vector<double>& v) {
    Estimate e;
    const double n = static_cast<double>(v.size());
    if (n < 1) return e;
    for (double x : v) e.mean += x;
    e.mean /= n;
    if (n > 1) {
        double s = 0.0;
        for (double x : v) s += (x - e.mean) * (x - e.mean);
        e.stdev = std::sqrt(s / (n - 1.0) / n);
    }
    return e;
}

Estimate combinedKeff(const std::vector<double>& a, const std::vector<double>& b, const std::vector<double>& c, const Estimate& fallback) {
    const std::size_t n = a.size();
    if (n < 4) return fallback;
    const std::vector<double>* x[3] = {&a, &b, &c};
    double mean[3];
    for (int i = 0; i < 3; ++i) {
        mean[i] = 0.0;
        for (double v : *x[i]) mean[i] += v;
        mean[i] /= static_cast<double>(n);
    }
    double cov[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            double s = 0.0;
            for (std::size_t k = 0; k < n; ++k) s += ((*x[i])[k] - mean[i]) * ((*x[j])[k] - mean[j]);
            cov[i][j] = s / static_cast<double>(n - 1);
        }
    const double det = cov[0][0] * (cov[1][1] * cov[2][2] - cov[1][2] * cov[2][1]) - cov[0][1] * (cov[1][0] * cov[2][2] - cov[1][2] * cov[2][0]) +
                       cov[0][2] * (cov[1][0] * cov[2][1] - cov[1][1] * cov[2][0]);
    if (!(std::abs(det) > 1e-300)) return fallback;
    double inv[3][3];
    inv[0][0] = (cov[1][1] * cov[2][2] - cov[1][2] * cov[2][1]) / det;
    inv[0][1] = (cov[0][2] * cov[2][1] - cov[0][1] * cov[2][2]) / det;
    inv[0][2] = (cov[0][1] * cov[1][2] - cov[0][2] * cov[1][1]) / det;
    inv[1][0] = (cov[1][2] * cov[2][0] - cov[1][0] * cov[2][2]) / det;
    inv[1][1] = (cov[0][0] * cov[2][2] - cov[0][2] * cov[2][0]) / det;
    inv[1][2] = (cov[0][2] * cov[1][0] - cov[0][0] * cov[1][2]) / det;
    inv[2][0] = (cov[1][0] * cov[2][1] - cov[1][1] * cov[2][0]) / det;
    inv[2][1] = (cov[0][1] * cov[2][0] - cov[0][0] * cov[2][1]) / det;
    inv[2][2] = (cov[0][0] * cov[1][1] - cov[0][1] * cov[1][0]) / det;
    double w[3], denom = 0.0;
    for (int i = 0; i < 3; ++i) {
        w[i] = inv[i][0] + inv[i][1] + inv[i][2];
        denom += w[i];
    }
    if (!(denom > 0.0)) return fallback;
    Estimate e;
    for (int i = 0; i < 3; ++i) e.mean += w[i] / denom * mean[i];
    e.stdev = std::sqrt(1.0 / denom / static_cast<double>(n));
    if (!std::isfinite(e.mean) || !std::isfinite(e.stdev) || e.stdev > 10.0 * std::max(fallback.stdev, 1e-12)) return fallback;
    return e;
}

QString unitsFor(ScoreKind kind) {
    switch (kind) {
    case ScoreKind::Flux: return QStringLiteral("particle·cm / source particle (per cm³)");
    case ScoreKind::Heating: return QStringLiteral("eV / source particle (per cm³)");
    case ScoreKind::Dose: return QStringLiteral("pSv / source particle");
    case ScoreKind::Current: return QStringLiteral("particle·cm / source particle (per cm³)");
    default: return QStringLiteral("reactions / source particle (per cm³)");
    }
}

bool scoreFromName(const QString& name, ScoreKind* kind) {
    if (name == "flux") *kind = ScoreKind::Flux;
    else if (name == "total") *kind = ScoreKind::Total;
    else if (name == "scatter") *kind = ScoreKind::Scatter;
    else if (name == "absorption") *kind = ScoreKind::Absorption;
    else if (name == "fission") *kind = ScoreKind::Fission;
    else if (name == "nu-fission") *kind = ScoreKind::NuFission;
    else if (name == "capture") *kind = ScoreKind::Capture;
    else if (name == "heating") *kind = ScoreKind::Heating;
    else if (name == "dose") *kind = ScoreKind::Dose;
    else if (name == "reaction") *kind = ScoreKind::Reaction;
    else if (name == "current") *kind = ScoreKind::Current;
    else return false;
    return true;
}

}

SimulationResults runSimulation(const Project& project, TransportModel& model, const RunCallbacks& callbacks) {
    SimulationResults results;
    results.mode = project.mode;
    results.title = project.title;
    results.particlesPerBatch = project.settings.particlesPerBatch;
    results.batches = project.settings.batches;
    const bool eigen = project.mode == SimMode::Eigenvalue;
    if (eigen && model.geometryMoves()) return runQuasiStatic(project, model, callbacks);
    results.inactive = eigen ? project.settings.inactiveBatches : 0;
    const long long nParticles = project.settings.particlesPerBatch;
    const int nBatches = project.settings.batches;

    if (eigen && !model.anyFissionable) {
        results.error = QStringLiteral("An eigenvalue run needs fissionable material, and none of the materials contains any.");
        return results;
    }
    if (!eigen && model.sources.empty()) {
        results.error = QStringLiteral("No source is defined.");
        return results;
    }

    Context ctx(model);
    ctx.eigen = eigen;
    const bool timeResolved = project.mode == SimMode::Transient && project.settings.timeSteps > 0 && project.settings.endTime > project.settings.startTime;
    ctx.masterSeed = static_cast<std::uint64_t>(std::max(1, project.settings.seed));
    const std::size_t nNuclides = model.nuclides.size();
    ctx.captureRx.assign(nNuclides, nullptr);
    ctx.heatingRx.assign(nNuclides, nullptr);
    for (std::size_t i = 0; i < nNuclides; ++i) {
        if (!model.nuclides[i]) continue;
        ctx.captureRx[i] = model.nuclides[i]->reaction(102);
        ctx.heatingRx[i] = model.nuclides[i]->reaction(301);
    }

    Aabb mesh = model.assembly;
    for (int i = 0; i < 3; ++i) {
        mesh.lo[i] -= 1e-6;
        mesh.hi[i] += 1e-6;
    }
    bool biasSource = false;
    if (project.settings.advanced.variance.sourceBiasing && !eigen) {
        biasSource = true;
        for (const Body& body : project.bodies)
            if (body.source.enabled && body.source.angle != AngleType::Isotropic) biasSource = false;
        if (!biasSource) results.warnings << QStringLiteral("Source biasing was skipped because it needs every source to be isotropic.");
    }
    std::unique_ptr<VarianceReduction> vr;
    if (project.settings.advanced.variance.any()) {
        vr = std::make_unique<VarianceReduction>(project.settings.advanced.variance, mesh);
        ctx.vr = vr.get();
    }
    for (const TallyDef& def : project.tallies) {
        ScoreKind kind;
        if (!scoreFromName(def.score, &kind)) {
            results.warnings << QStringLiteral("\"%1\" is not available in this version and was skipped.").arg(def.name);
            continue;
        }
        const bool forNeutron = def.particles.contains(QStringLiteral("Neutron"));
        const bool forPhoton = def.particles.contains(QStringLiteral("Photon")) && model.anyPhotonSource;
        const bool chargedKind = kind == ScoreKind::Flux || kind == ScoreKind::Heating;
        std::vector<int> chargedFamilies;
        if (chargedKind && model.anyPhotonSource) {
            if (model.transportElectrons && (def.particles.contains(particleName(ParticleType::Electron)) || (kind == ScoreKind::Heating && def.particles.contains(QStringLiteral("Photon"))))) chargedFamilies.push_back(1);
            if (model.transportIons) {
                if (def.particles.contains(particleName(ParticleType::Proton))) chargedFamilies.push_back(3);
                if (def.particles.contains(particleName(ParticleType::Alpha))) chargedFamilies.push_back(4);
                if (def.particles.contains(particleName(ParticleType::HeavyIon))) chargedFamilies.push_back(5);
            }
        }
        const bool forElectron = !chargedFamilies.empty();
        const bool photonScore = kind == ScoreKind::Flux || kind == ScoreKind::Total || kind == ScoreKind::Scatter || kind == ScoreKind::Absorption || kind == ScoreKind::Heating || kind == ScoreKind::Dose || kind == ScoreKind::Current;
        if (!forNeutron && !(forPhoton && photonScore) && !forElectron) {
            results.warnings << QStringLiteral("\"%1\" selects only particle types or scores that are not available in this run and was skipped.").arg(def.name);
            continue;
        }
        if (kind == ScoreKind::Reaction) {
            bool found = false;
            for (std::size_t i = 0; i < nNuclides && !found; ++i) found = model.nuclides[i] && model.nuclides[i]->reaction(def.reactionMt);
            if (!found) {
                results.warnings << QStringLiteral("\"%1\" asks for reaction MT %2, which none of the nuclides in this model has, and was skipped.").arg(def.name).arg(def.reactionMt);
                continue;
            }
        }
        std::vector<int> particleFlags;
        if (forNeutron) particleFlags.push_back(0);
        if (forPhoton && photonScore) particleFlags.push_back(1);
        for (const int family : chargedFamilies) particleFlags.push_back(10 + family);
        const std::size_t firstOfDef = ctx.tallies.size();
        for (const int flag : particleFlags) {
            const bool isPhoton = flag == 1;
            MeshTally t;
            t.def = def;
            t.kind = kind;
            t.neutron = flag == 0;
            t.photon = isPhoton;
            t.charged = flag >= 10 ? flag - 10 : 0;
            t.component = std::clamp(def.component, 0, 2);
            if (kind == ScoreKind::Reaction) {
                t.reactionRx.assign(nNuclides, nullptr);
                for (std::size_t i = 0; i < nNuclides; ++i)
                    if (model.nuclides[i]) t.reactionRx[i] = model.nuclides[i]->reaction(def.reactionMt);
            }
            if (kind == ScoreKind::Dose) {
                t.dose = DoseTable::forParticle(isPhoton ? QStringLiteral("Photon") : QStringLiteral("Neutron"));
                t.doseGeometry = std::max(0, static_cast<int>(DoseTable::geometries().indexOf(def.doseGeometry)));
            }
            t.lo = mesh.lo;
            t.hi = mesh.hi;
            const Vec3 size = mesh.size();
            const double longest = std::max({size.x, size.y, size.z});
            const double edge = longest / std::max(4, def.resolution);
            for (int i = 0; i < 3; ++i) {
                t.n[i] = std::clamp(static_cast<int>(std::ceil(size[i] / edge)), 1, 512);
                t.h[i] = size[i] / t.n[i];
            }
            t.voxels = static_cast<std::size_t>(t.n[0]) * static_cast<std::size_t>(t.n[1]) * static_cast<std::size_t>(t.n[2]);
            t.ne = std::max(1, def.energyGroups);
            t.edges.assign(static_cast<std::size_t>(t.ne) + 1, 0.0);
            const double eLow = std::max(def.energyMinEv, 1e-5);
            const double eHigh = std::max(def.energyMaxEv, eLow * 1.0000001);
            if (t.ne == 1) {
                t.edges[0] = def.energyMinEv;
                t.edges[1] = def.energyMaxEv;
            } else {
                for (int g = 0; g <= t.ne; ++g) t.edges[static_cast<std::size_t>(g)] = eLow * std::pow(eHigh / eLow, static_cast<double>(g) / t.ne);
                t.edges[static_cast<std::size_t>(t.ne)] = eHigh;
            }
            t.layer = t.voxels * static_cast<std::size_t>(t.ne > 1 ? t.ne + 1 : 1);
            if (timeResolved) {
                t.nt = project.settings.timeSteps;
                t.timeLo = project.settings.startTime;
                t.timeHi = project.settings.endTime;
                t.timeStep = (t.timeHi - t.timeLo) / t.nt;
            }
            const std::size_t bins = t.layer * static_cast<std::size_t>(t.nt);
            t.batch.assign(bins, 0.0);
            t.sum.assign(bins, 0.0);
            t.sumSq.assign(bins, 0.0);
            ctx.tallies.push_back(std::move(t));
        }
        for (std::size_t i = firstOfDef; i < ctx.tallies.size(); ++i)
            for (std::size_t j = i + 1; j < ctx.tallies.size(); ++j) {
                CrossAccum c;
                c.a = static_cast<int>(i);
                c.b = static_cast<int>(j);
                c.sum.assign(ctx.tallies[i].batch.size(), 0.0);
                ctx.cross.push_back(std::move(c));
            }
    }

    int threads = 1;
#ifdef _OPENMP
    threads = omp_get_max_threads();
#endif
    results.threads = threads;
    std::vector<ThreadData> data(static_cast<std::size_t>(threads));
    for (ThreadData& td : data) {
        td.micro.assign(nNuclides, MicroXs{});
        td.photonXs.assign(model.elements.size(), PhotonXs{});
    }

    SourceClock clock;
    clock.timeResolved = timeResolved;
    clock.start = project.settings.startTime;
    clock.end = project.settings.endTime;
    ctx.timeResolved = timeResolved;
    ctx.timeEnd = project.settings.endTime;

    std::vector<double> cumulative;
    double totalIntensity = 0.0;
    for (const SourceSpec& s : model.sources) {
        double window = 1.0;
        if (timeResolved) window = s.def.timed ? std::max(0.0, s.def.stopTime - s.def.startTime) : project.settings.endTime - project.settings.startTime;
        if (timeResolved && window <= 0.0) window = 1e-300;
        totalIntensity += s.emission >= 0 ? model.emission[static_cast<std::size_t>(s.emission)].total() : s.def.intensity * window;
        cumulative.push_back(totalIntensity);
    }
    results.sourceIntensity = totalIntensity;

    std::uint64_t sourceSeed = initSeed(0, ctx.masterSeed ^ 0xD1B54A32D192ED03ULL);
    std::vector<Particle> source(static_cast<std::size_t>(nParticles));
    if (eigen) {
        for (Particle& p : source) p = sampleInitialFissionSource(model, &sourceSeed);
    }

    EntropyMesh entropyMesh;
    if (eigen) entropyMesh = makeEntropyMesh(model.fissionBox, nParticles);

    std::vector<double> kc, ka, kt, leak, leakEnergy, depEnergy, reactEnergy;
    std::vector<double> runningCollision;
    const auto start = std::chrono::steady_clock::now();
    std::uint64_t historyCounter = 0;

    for (int batch = 1; batch <= nBatches; ++batch) {
        if (callbacks.cancelled && callbacks.cancelled()) {
            results.cancelled = true;
            break;
        }
        const bool active = batch > results.inactive;
        for (ThreadData& td : data) {
            td.bank.clear();
            td.kCollision = td.kAbsorption = td.kTracklength = td.leakage = td.leakageEnergy = td.depositedEnergy = td.reactionEnergy = 0.0;
        }
        for (MeshTally& t : ctx.tallies) std::fill(t.batch.begin(), t.batch.end(), 0.0);

        const std::uint64_t batchBase = historyCounter;
        const std::uint64_t masterSeed = ctx.masterSeed;
        const int particleCount = static_cast<int>(std::min<long long>(nParticles, 2000000000LL));
#pragma omp parallel for schedule(dynamic, 32)
        for (int i = 0; i < particleCount; ++i) {
            if (ctx.abort.load()) continue;
            int tid = 0;
#ifdef _OPENMP
            tid = omp_get_thread_num();
#endif
            ThreadData& td = data[static_cast<std::size_t>(tid)];
            Particle p;
            if (eigen) {
                p = source[static_cast<std::size_t>(i)];
            } else {
                std::uint64_t s = initSeed(batchBase + static_cast<std::uint64_t>(i), masterSeed ^ 0xA24BAED4963EE407ULL);
                p = sampleFixedSource(model, cumulative, clock, &s);
            }
            p.weight = 1.0;
            if (biasSource) {
                std::uint64_t bs = initSeed(batchBase + static_cast<std::uint64_t>(i), masterSeed ^ 0x2545F4914F6CDD1DULL);
                p.weight = biasSourceDirection(project.settings.advanced.variance, &p.u, &bs);
            }
            p.wgtBorn = p.weight;
            p.wgtWwBorn = -1.0;
            p.wwFactor = 0.0;
            p.nSplit = 0;
            p.id = batchBase + static_cast<std::uint64_t>(i);
            p.progeny = 0;
            p.seed = initSeed(p.id, masterSeed);
            p.urrSeed = initSeed(p.id, masterSeed ^ 0x9E3779B97F4A7C15ULL);
            p.alive = true;
            runHistory(ctx, p, td);
        }
        historyCounter += static_cast<std::uint64_t>(nParticles);
        if (vr) vr->endBatch(batch, static_cast<double>(nParticles));
        if (ctx.abort.load()) {
            results.error = ctx.abortReason.isEmpty() ? QStringLiteral("The simulation stopped because of an internal error.") : ctx.abortReason;
            break;
        }

        BatchRecord rec;
        rec.active = active;
        double c = 0, a = 0, t = 0, l = 0, le = 0, de = 0, re = 0;
        std::vector<FissionSite> bank;
        for (ThreadData& td : data) {
            c += td.kCollision;
            a += td.kAbsorption;
            t += td.kTracklength;
            l += td.leakage;
            le += td.leakageEnergy;
            de += td.depositedEnergy;
            re += td.reactionEnergy;
            results.lostParticles += td.lost;
            td.lost = 0;
            bank.insert(bank.end(), td.bank.begin(), td.bank.end());
        }
        const double n = static_cast<double>(nParticles);
        rec.kCollision = c / n;
        rec.kAbsorption = a / n;
        rec.kTracklength = t / n;
        rec.leakage = l / n;
        rec.leakageEnergy = le / n;
        rec.depositedEnergy = de / n;
        rec.reactionEnergy = re / n;

        if (eigen) {
            if (bank.empty()) {
                results.error = QStringLiteral("No fission sites were produced in batch %1. The system is deeply subcritical or the source is outside the fuel.").arg(batch);
                break;
            }
            std::sort(bank.begin(), bank.end(), [](const FissionSite& x, const FissionSite& y) {
                return x.parent != y.parent ? x.parent < y.parent : x.progeny < y.progeny;
            });
            rec.entropy = shannonEntropy(entropyMesh, bank);
            const double stride = static_cast<double>(bank.size()) / n;
            std::uint64_t seed = initSeed(static_cast<std::uint64_t>(batch), ctx.masterSeed ^ 0x2545F4914F6CDD1DULL);
            const double offset = prn(&seed) * stride;
            for (long long i = 0; i < nParticles; ++i) {
                std::size_t idx = static_cast<std::size_t>(std::floor(offset + static_cast<double>(i) * stride));
                idx = std::min(idx, bank.size() - 1);
                Particle p;
                p.r = bank[idx].r;
                p.u = bank[idx].u;
                p.energy = bank[idx].energy;
                source[static_cast<std::size_t>(i)] = p;
            }
            if (active) {
                kc.push_back(rec.kCollision);
                ka.push_back(rec.kAbsorption);
                kt.push_back(rec.kTracklength);
                const Estimate e = meanOf(kc);
                rec.kRunning = e.mean;
                rec.kRunningStdev = e.stdev;
                ctx.keff = e.mean;
            } else {
                rec.kRunning = rec.kCollision;
                ctx.keff = rec.kCollision;
            }
        }
        if (active) {
            leak.push_back(rec.leakage);
            leakEnergy.push_back(rec.leakageEnergy);
            depEnergy.push_back(rec.depositedEnergy);
            reactEnergy.push_back(rec.reactionEnergy);
            for (CrossAccum& c : ctx.cross) {
                const MeshTally& ta = ctx.tallies[static_cast<std::size_t>(c.a)];
                const MeshTally& tb = ctx.tallies[static_cast<std::size_t>(c.b)];
                for (std::size_t b = 0; b < c.sum.size(); ++b) c.sum[b] += (ta.batch[b] / n) * (tb.batch[b] / n);
            }
            for (MeshTally& tl : ctx.tallies) {
                for (std::size_t b = 0; b < tl.batch.size(); ++b) {
                    const double v = tl.batch[b] / n;
                    tl.sum[b] += v;
                    tl.sumSq[b] += v * v;
                }
            }
        }
        results.history.push_back(rec);
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (callbacks.onBatch) callbacks.onBatch(batch, nBatches, rec, elapsed);
    }

    results.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    results.totalHistories = static_cast<long long>(historyCounter);
    if (!results.error.isEmpty()) return results;

    const std::size_t nActive = leak.size();
    results.leakage = meanOf(leak);
    results.leakageEnergy = meanOf(leakEnergy);
    results.depositedEnergy = meanOf(depEnergy);
    results.reactionEnergy = meanOf(reactEnergy);
    if (eigen && nActive > 0) {
        results.kCollision = meanOf(kc);
        results.kAbsorption = meanOf(ka);
        results.kTracklength = meanOf(kt);
        results.kCombined = combinedKeff(kc, ka, kt, results.kCollision);
    }
    for (const MeshTally& t : ctx.tallies) {
        TallyResult r;
        r.def = t.def;
        r.score = t.kind;
        r.nx = t.n[0];
        r.ny = t.n[1];
        r.nz = t.n[2];
        r.lo = t.lo;
        r.hi = t.hi;
        r.units = unitsFor(t.kind);
        r.nt = t.nt;
        r.timeLo = t.timeLo;
        r.timeHi = t.timeHi;
        r.particle = t.photon ? QStringLiteral("Photon") : (t.charged ? particleName(t.charged == 1 ? ParticleType::Electron : (t.charged == 3 ? ParticleType::Proton : (t.charged == 4 ? ParticleType::Alpha : ParticleType::HeavyIon))) : QStringLiteral("Neutron"));
        r.ne = t.ne;
        r.energyEdges = t.edges;
        const std::size_t bins = t.sum.size();
        r.mean.assign(bins, 0.0);
        r.stdev.assign(bins, 0.0);
        const double na = static_cast<double>(nActive);
        const double voxel = t.h[0] * t.h[1] * t.h[2];
        for (std::size_t b = 0; b < bins; ++b) {
            if (na < 1.0) break;
            const double mean = t.sum[b] / na;
            r.mean[b] = mean / voxel;
            if (na > 1.0) {
                const double var = std::max(0.0, (t.sumSq[b] / na - mean * mean) / (na - 1.0));
                r.stdev[b] = std::sqrt(var) / voxel;
            }
        }
        results.tallies.push_back(std::move(r));
    }
    if (nActive > 1) {
        const double na = static_cast<double>(nActive);
        for (const CrossAccum& c : ctx.cross) {
            const MeshTally& ta = ctx.tallies[static_cast<std::size_t>(c.a)];
            const MeshTally& tb = ctx.tallies[static_cast<std::size_t>(c.b)];
            const double voxel = ta.h[0] * ta.h[1] * ta.h[2];
            TallyCovariance cov;
            cov.a = c.a;
            cov.b = c.b;
            cov.value.assign(c.sum.size(), 0.0);
            for (std::size_t b = 0; b < c.sum.size(); ++b) {
                const double ma = ta.sum[b] / na, mb = tb.sum[b] / na;
                cov.value[b] = (c.sum[b] / na - ma * mb) / (na - 1.0) / (voxel * voxel);
            }
            results.covariances.push_back(std::move(cov));
        }
    }
    results.ok = !results.cancelled;
    return results;
}

}
