#include "transport/charged/IonPhysics.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "transport/PhotonData.h"
#include "transport/Rng.h"

static void initChargedResources() { Q_INIT_RESOURCE(charged); }

namespace keff::transport::charged {

namespace {

constexpr double kElectronRadiusCm = 2.8179403262e-13;
constexpr double kTwoPiMc2Re2 = 2.0 * kPi * kElectronRadiusCm * kElectronRadiusCm * kMassElectronEv;
constexpr double kAvogadro = 6.02214076e23;
constexpr double kBarnPerCm2 = 1.0e24;
constexpr double kFineStructure = 1.0 / 137.035999084;
constexpr double kHardCutSigmas = 4.0;
constexpr int kCutIterations = 4;

struct ElementStopping {
    std::vector<double> energyEv;
    std::vector<double> massStopping;
};

struct ReferenceData {
    std::map<int, ElementStopping> proton;
    std::map<int, ElementStopping> alpha;
    std::vector<double> fermiVelocity;
};

const std::pair<const char*, int> kSymbols[] = {{"H", 1},  {"He", 2},  {"Be", 4},  {"C", 6},   {"N", 7},   {"O", 8},   {"Ne", 10}, {"Al", 13}, {"Si", 14},
                                                {"Ar", 18}, {"Ti", 22}, {"Fe", 26}, {"Cu", 29}, {"Ge", 32}, {"Kr", 36}, {"Mo", 42}, {"Ag", 47}, {"Sn", 50},
                                                {"Xe", 54}, {"Gd", 64}, {"W", 74},  {"Pt", 78}, {"Au", 79}, {"Pb", 82}, {"U", 92}};

QJsonObject readJson(const char* path) {
    QFile f(QString::fromUtf8(path));
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error("the bundled ion data could not be opened");
    return QJsonDocument::fromJson(f.readAll()).object();
}

std::map<int, ElementStopping> loadTable(const char* path) {
    const QJsonObject o = readJson(path);
    std::vector<double> e;
    for (const QJsonValue& v : o["energy"].toArray()) e.push_back(v.toDouble() * 1.0e6);
    const QJsonObject mats = o["materials"].toObject();
    std::map<int, ElementStopping> out;
    for (const auto& [symbol, z] : kSymbols) {
        const QJsonArray a = mats[QStringLiteral("G4_") + QString::fromUtf8(symbol)].toArray();
        if (a.isEmpty()) continue;
        ElementStopping s;
        s.energyEv = e;
        for (const QJsonValue& v : a) s.massStopping.push_back(v.toDouble());
        out[z] = std::move(s);
    }
    return out;
}

const ReferenceData& reference() {
    static const ReferenceData data = [] {
        initChargedResources();
        ReferenceData d;
        d.proton = loadTable(":/charged/pstar.json");
        d.alpha = loadTable(":/charged/astar.json");
        for (const QJsonValue& v : readJson(":/charged/ion_parameters.json")["fermi_velocity"].toArray()) d.fermiVelocity.push_back(v.toDouble());
        return d;
    }();
    return data;
}

double betheAtom(double z, double iEv, double chargeSquared, double massEv, double kinetic) {
    const double gamma = 1.0 + kinetic / massEv;
    const double beta2 = 1.0 - 1.0 / (gamma * gamma);
    const double ratio = kMassElectronEv / massEv;
    const double tmax = 2.0 * kMassElectronEv * beta2 * gamma * gamma / (1.0 + 2.0 * gamma * ratio + ratio * ratio);
    const double arg = 2.0 * kMassElectronEv * beta2 * gamma * gamma * tmax / (iEv * iEv);
    return kTwoPiMc2Re2 * z * chargeSquared / beta2 * (std::log(arg) - 2.0 * beta2);
}

double tableValue(const ElementStopping& s, double e) {
    if (e <= s.energyEv.front()) return s.massStopping.front() * std::sqrt(e / s.energyEv.front());
    return interpolateLogLog(s.energyEv, s.massStopping, e);
}

double perAtomMeasured(const ElementStopping& s, double e, double a) { return tableValue(s, e) * 1.0e6 * a / kAvogadro; }

std::vector<double> atomCurve(const std::map<int, ElementStopping>& tables, int z, double a, double iEv, double chargeSquaredHigh, double massEv, const std::vector<double>& grid) {
    std::vector<double> out(grid.size(), 0.0);
    const auto it = tables.find(z);
    if (it == tables.end()) return out;
    const ElementStopping& s = it->second;
    const double eMax = s.energyEv.back();
    const double scale = perAtomMeasured(s, eMax, a) / betheAtom(z, iEv, chargeSquaredHigh, massEv, eMax);
    for (std::size_t i = 0; i < grid.size(); ++i) out[i] = grid[i] <= eMax ? perAtomMeasured(s, grid[i], a) : scale * betheAtom(z, iEv, chargeSquaredHigh, massEv, grid[i]);
    return out;
}

double heliumCharge(double reducedEnergy, double z) {
    static const double c[6] = {0.2865, 0.1266, -0.001429, 0.02402, -0.01135, 0.001475};
    const double qq = std::max(0.0, std::log(std::max(reducedEnergy, 1.0e3) / 1.0e3 * kAtomicMassEv / kProtonMassEv));
    double x = c[0];
    double y = 1.0;
    for (int i = 1; i < 6; ++i) {
        y *= qq;
        x += y * c[i];
    }
    const double ex = x < 0.2 ? x * (1.0 - 0.5 * x) : 1.0 - std::exp(-x);
    const double tq = 7.6 - qq;
    const double tq2 = tq * tq;
    double tt = 0.007 + 0.00005 * z;
    tt *= tq2 < 0.2 ? (1.0 - tq2 + 0.5 * tq2 * tq2) : std::exp(-tq2);
    return 2.0 * (1.0 + tt) * std::sqrt(ex);
}

}

double ionMass(int z, int a) {
    if (z == 1 && a == 1) return kProtonMassEv;
    if (z == 2 && a == 4) return kAlphaMassEv;
    return a * kAtomicMassEv;
}

std::unique_ptr<IonTables> buildIonTables(const std::vector<BremsstrahlungComponent>& components, const std::vector<double>& massNumbers, double massDensity, int excludeZ) {
    const ReferenceData& ref = reference();
    auto t = std::make_unique<IonTables>();
    const int n = 200;
    for (int i = 0; i < n; ++i) {
        const double e = 1.0e3 * std::pow(1.0e9 / 1.0e3, static_cast<double>(i) / (n - 1));
        t->energy.push_back(e);
        t->energyAlpha.push_back(e * kAlphaMassEv / kProtonMassEv);
    }
    t->sProton.assign(n, 0.0);
    t->sAlpha.assign(n, 0.0);
    t->massDensity = massDensity;
    double norm = 0.0;
    double vf = 0.0;
    double zeff = 0.0;
    double nel = 0.0;
    for (std::size_t k = 0; k < components.size(); ++k) {
        const double density = components[k].atomDensity * kBarnPerCm2;
        const int z = components[k].element->Z;
        norm += density;
        zeff += density * z;
        nel += density * z;
        vf += density * ref.fermiVelocity[static_cast<std::size_t>(z - 1)];
    }
    for (std::size_t k = 0; k < components.size(); ++k) {
        const double density = components[k].atomDensity * kBarnPerCm2;
        const int z = components[k].element->Z;
        const double a = massNumbers[k];
        const double iEv = components[k].element->meanExcitationEnergy();
        std::vector<double> sp(n, 0.0);
        std::vector<double> sa(n, 0.0);
        if (ref.proton.count(z) && z != excludeZ) {
            sp = atomCurve(ref.proton, z, a, iEv, 1.0, kProtonMassEv, t->energy);
            sa = atomCurve(ref.alpha, z, a, iEv, 4.0, kAlphaMassEv, t->energyAlpha);
        } else {
            int lo = 0;
            int hi = 0;
            for (const auto& [symbol, zz] : kSymbols) {
                (void)symbol;
                if (zz < z) lo = zz;
                if (zz > z && hi == 0) hi = zz;
            }
            if (lo == 0) lo = hi;
            if (hi == 0) hi = lo;
            const double f = hi == lo ? 0.0 : static_cast<double>(z - lo) / (hi - lo);
            const std::vector<double> pl = atomCurve(ref.proton, lo, a, iEv, 1.0, kProtonMassEv, t->energy);
            const std::vector<double> ph = atomCurve(ref.proton, hi, a, iEv, 1.0, kProtonMassEv, t->energy);
            const std::vector<double> al = atomCurve(ref.alpha, lo, a, iEv, 4.0, kAlphaMassEv, t->energyAlpha);
            const std::vector<double> ah = atomCurve(ref.alpha, hi, a, iEv, 4.0, kAlphaMassEv, t->energyAlpha);
            for (int i = 0; i < n; ++i) {
                sp[static_cast<std::size_t>(i)] = pl[static_cast<std::size_t>(i)] * (1.0 - f) + ph[static_cast<std::size_t>(i)] * f;
                sa[static_cast<std::size_t>(i)] = al[static_cast<std::size_t>(i)] * (1.0 - f) + ah[static_cast<std::size_t>(i)] * f;
            }
        }
        for (int i = 0; i < n; ++i) {
            t->sProton[static_cast<std::size_t>(i)] += density * sp[static_cast<std::size_t>(i)];
            t->sAlpha[static_cast<std::size_t>(i)] += density * sa[static_cast<std::size_t>(i)];
        }
    }
    for (std::size_t k = 0; k < components.size(); ++k) {
        IonScatterTarget target;
        target.z = components[k].element->Z;
        target.density = components[k].atomDensity * kBarnPerCm2;
        target.massEv = target.z == 1 && massNumbers[k] < 1.5 ? kProtonMassEv : massNumbers[k] * kAtomicMassEv - target.z * kMassElectronEv;
        t->targets.push_back(target);
    }
    t->electronDensity = nel;
    t->zEffective = zeff / norm;
    const double vfm = vf / norm;
    t->fermiEnergy = 25.0e3 * vfm * vfm;
    t->radiationLength = radiationLength(components);
    for (int pass = 0; pass < 2; ++pass) {
        const std::vector<double>& e = pass == 0 ? t->energy : t->energyAlpha;
        const std::vector<double>& s = pass == 0 ? t->sProton : t->sAlpha;
        std::vector<double>& r = pass == 0 ? t->csdaProton : t->csdaAlpha;
        r.assign(n, 0.0);
        r[0] = 2.0 * e[0] / s[0];
        for (int i = 1; i < n; ++i) {
            const double a = e[static_cast<std::size_t>(i - 1)];
            const double b = e[static_cast<std::size_t>(i)];
            double sum = 0.0;
            const int m = 16;
            for (int j = 0; j < m; ++j) {
                const double e1 = a * std::pow(b / a, static_cast<double>(j) / m);
                const double e2 = a * std::pow(b / a, static_cast<double>(j + 1) / m);
                sum += 0.5 * (e1 / interpolateLogLog(e, s, e1) + e2 / interpolateLogLog(e, s, e2)) * std::log(e2 / e1);
            }
            r[static_cast<std::size_t>(i)] = r[static_cast<std::size_t>(i - 1)] + sum;
        }
    }
    return t;
}

double ionEffectiveCharge(const IonTables& t, int z, double massEv, double kinetic, double* chargeCorrection) {
    if (chargeCorrection) *chargeCorrection = 1.0;
    if (z <= 1) return z;
    const double reduced = kinetic * kProtonMassEv / massEv;
    if (reduced > z * 20.0e6) return z;
    const double reducedClamped = std::max(reduced, 1.0e3);
    if (z == 2) return heliumCharge(reducedClamped, t.zEffective);
    const double zi13 = std::cbrt(static_cast<double>(z));
    const double zi23 = zi13 * zi13;
    const double v1sq = reducedClamped / t.fermiEnergy;
    const double vFsq = t.fermiEnergy / 25.0e3;
    const double vF = std::sqrt(vFsq);
    const double y = v1sq > 1.0 ? vF * std::sqrt(v1sq) * (1.0 + 0.2 / v1sq) / zi23 : 0.692308 * vF * (1.0 + 0.666666 * v1sq + v1sq * v1sq / 15.0) / zi23;
    const double y3 = std::exp(0.3 * std::log(y));
    const double q = std::max(1.0 - std::exp(0.803 * y3 - 1.3167 * y3 * y3 - 0.38157 * y - 0.008983 * y * y), 1.0 / z);
    const double tq = 7.6 - std::log(reducedClamped / 1.0e3);
    const double sq = 1.0 + (0.18 + 0.0015 * t.zEffective) * std::exp(-tq * tq) / (static_cast<double>(z) * z);
    const double lambda = 10.0 * vF * std::pow(1.0 - q, 2.0 / 3.0) / (zi13 * (6.0 + q));
    const double xx = (0.5 / q - 0.5) * std::log(1.0 + lambda * lambda) / vFsq;
    if (chargeCorrection) *chargeCorrection = sq * (1.0 + xx);
    return z * q;
}

double ionStoppingPower(const IonTables& t, int z, double massEv, double kinetic) {
    if (z == 1) return interpolateLogLog(t.energy, t.sProton, kinetic * kProtonMassEv / massEv);
    if (z == 2) return interpolateLogLog(t.energyAlpha, t.sAlpha, kinetic * kAlphaMassEv / massEv);
    double correction = 1.0;
    const double q = ionEffectiveCharge(t, z, massEv, kinetic, &correction);
    const double tp = kinetic * kProtonMassEv / massEv;
    return q * q * correction * interpolateLogLog(t.energy, t.sProton, tp);
}


double ionScreening(int zProjectile, int zTarget, double mom2, double invBeta2) {
    const double a0 = kMassElectronEv / 0.88534;
    const double alpha2 = kFineStructure * kFineStructure;
    const double x = zProjectile == 1 ? a0 * std::cbrt(static_cast<double>(zTarget)) : a0 * (std::pow(static_cast<double>(zProjectile), 0.23) + std::pow(static_cast<double>(zTarget), 0.23));
    double screen = alpha2 * x * x / mom2;
    const double q2 = static_cast<double>(zProjectile) * zProjectile;
    double corr = 5.0 * 2.0 * kPi * zTarget * std::sqrt(q2 * alpha2);
    corr = std::exp(std::log(corr) * 0.04);
    screen *= 0.5 * (1.13 + corr * 3.76 * static_cast<double>(zTarget) * zTarget * q2 * invBeta2 * alpha2);
    return screen;
}

double ionCoulombFactor(int zProjectile, int zTarget, double mom2, double invBeta2) {
    const double p0 = kMassElectronEv * kElectronRadiusCm;
    return 2.0 * kPi * p0 * p0 * static_cast<double>(zTarget) * zTarget * static_cast<double>(zProjectile) * zProjectile * invBeta2 / mom2;
}

double ionHardCrossSection(double factor, double screening, double xCut) {
    if (xCut >= 2.0) return 0.0;
    return factor * (2.0 - xCut) / ((xCut + screening) * (2.0 + screening));
}

double ionSoftMoment(double factor, double screening, double xCut) {
    const double ratio = xCut / screening;
    return factor * (std::log1p(ratio) - ratio / (1.0 + ratio));
}

double ionSampleOneMinusCos(double screening, double xCut, double xi) {
    const double x1 = xCut + screening;
    const double x2 = 2.0 + screening;
    const double dx = 2.0 - xCut;
    return std::clamp(x1 * x2 / (x1 + xi * dx) - screening, 0.0, 2.0);
}

namespace {

struct TargetKinematics {
    double factor = 0.0;
    double screening = 0.0;
    double rate = 0.0;
};

struct ScatterPlan {
    bool active = false;
    double xCut = 2.0;
    double hardRate = 0.0;
    double softRate = 0.0;
    std::vector<TargetKinematics>* terms = nullptr;
};

void centreOfMass(double projectileMass, double targetMass, double kinetic, double& mom2, double& invBeta2) {
    const double eTot = kinetic + projectileMass;
    const double pLab = std::sqrt(kinetic * (kinetic + 2.0 * projectileMass));
    const double eCm = std::sqrt(projectileMass * projectileMass + targetMass * targetMass + 2.0 * eTot * targetMass);
    const double mu = projectileMass * targetMass / eCm;
    const double pCm = pLab * targetMass / eCm;
    mom2 = pCm * pCm;
    invBeta2 = 1.0 + mu * mu / mom2;
}

struct ScreenCache {
    const IonTables* tables = nullptr;
    int z = -1;
    std::vector<double> base;
    std::vector<double> corr;
};

ScatterPlan planScattering(const IonTables& t, int z, double massEv, double kinetic, double length, double highlandTheta) {
    ScatterPlan plan;
    thread_local std::vector<TargetKinematics> terms;
    thread_local ScreenCache cache;
    const double alpha2 = kFineStructure * kFineStructure;
    if (cache.tables != &t || cache.z != z || cache.base.size() != t.targets.size()) {
        cache.tables = &t;
        cache.z = z;
        cache.base.clear();
        cache.corr.clear();
        const double a0 = kMassElectronEv / 0.88534;
        const double q2 = static_cast<double>(z) * z;
        for (const IonScatterTarget& target : t.targets) {
            const double x = z == 1 ? a0 * std::cbrt(static_cast<double>(target.z)) : a0 * (std::pow(static_cast<double>(z), 0.23) + std::pow(static_cast<double>(target.z), 0.23));
            cache.base.push_back(alpha2 * x * x);
            const double corr = std::exp(std::log(5.0 * 2.0 * kPi * target.z * std::sqrt(q2 * alpha2)) * 0.04);
            cache.corr.push_back(0.5 * corr * 3.76 * static_cast<double>(target.z) * target.z * q2 * alpha2);
        }
    }
    terms.clear();
    for (std::size_t i = 0; i < t.targets.size(); ++i) {
        const IonScatterTarget& target = t.targets[i];
        TargetKinematics k;
        double mom2 = 0.0;
        double invBeta2 = 1.0;
        centreOfMass(massEv, target.massEv, kinetic, mom2, invBeta2);
        k.factor = ionCoulombFactor(z, target.z, mom2, invBeta2);
        k.screening = cache.base[i] / mom2 * (0.5 * 1.13 + cache.corr[i] * invBeta2);
        k.rate = target.density;
        terms.push_back(k);
    }
    plan.terms = &terms;
    double xCut = 1.0 - std::cos(std::min(kHardCutSigmas * highlandTheta, kPi));
    for (int it = 0; it < kCutIterations; ++it) {
        double soft = 0.0;
        for (const TargetKinematics& k : terms) soft += k.rate * ionSoftMoment(k.factor, k.screening, xCut);
        const double theta = std::sqrt(std::max(length * soft, 0.0));
        xCut = 1.0 - std::cos(std::min(kHardCutSigmas * theta, kPi));
    }
    plan.xCut = xCut;
    for (const TargetKinematics& k : terms) {
        plan.hardRate += k.rate * ionHardCrossSection(k.factor, k.screening, xCut);
        plan.softRate += k.rate * ionSoftMoment(k.factor, k.screening, xCut);
    }
    plan.active = plan.hardRate > 0.0 && xCut < 2.0;
    return plan;
}

void hardScatter(const IonTables& t, const ScatterPlan& plan, int z, double massEv, double& kinetic, Vec3& u, std::uint64_t* seed, double& recoil) {
    double pick = prn(seed) * plan.hardRate;
    std::size_t index = 0;
    for (std::size_t i = 0; i < plan.terms->size(); ++i) {
        const TargetKinematics& k = (*plan.terms)[i];
        pick -= k.rate * ionHardCrossSection(k.factor, k.screening, plan.xCut);
        index = i;
        if (pick <= 0.0) break;
    }
    const TargetKinematics& k = (*plan.terms)[index];
    const double targetMass = t.targets[index].massEv;
    const double z1 = ionSampleOneMinusCos(k.screening, plan.xCut, prn(seed));
    const double cost = 1.0 - z1;
    const double sint = std::sqrt(z1 * (1.0 + cost));
    const double phi = 2.0 * kPi * prn(seed);
    const double pTot = std::sqrt(kinetic * (kinetic + 2.0 * massEv));
    const double e1 = massEv + kinetic;
    const double eTotal = e1 + targetMass;
    const double beta = pTot / eTotal;
    const double gamma = eTotal / std::sqrt(eTotal * eTotal - pTot * pTot);
    const double pCmLongitudinal = gamma * (pTot - beta * e1);
    const double eCm = gamma * (e1 - beta * pTot);
    const double px = pCmLongitudinal * sint;
    const double pz = pCmLongitudinal * cost;
    const double pzLab = gamma * (pz + beta * eCm);
    const double eLab = gamma * (eCm + beta * pz);
    const double pLab = std::sqrt(px * px + pzLab * pzLab);
    const double cosLab = std::clamp(pzLab / pLab, -1.0, 1.0);
    u = rotateDirection(u, cosLab, phi);
    const double finalKinetic = std::max(eLab - massEv, 0.0);
    recoil = std::max(kinetic - finalKinetic, 0.0);
    kinetic = finalKinetic;
}

}

ChargedStep ionStep(const IonTables& t, int z, double massEv, double& kinetic, Vec3& r, Vec3& u, double maxLength, std::uint64_t* seed) {
    ChargedStep step;
    const double low = 1.0e3 * massEv / kProtonMassEv;
    if (kinetic <= low) {
        step.deposit = kinetic;
        step.stopped = true;
        kinetic = 0.0;
        return step;
    }
    const double s0 = ionStoppingPower(t, z, massEv, kinetic);
    double length = std::min(maxLength, std::max(0.05 * kinetic / s0, 1.0e-7));
    const double q = z == 1 ? 1.0 : ionEffectiveCharge(t, z, massEv, kinetic, nullptr);
    ScatterPlan plan;
    bool hard = false;
    if (t.singleScattering && !t.targets.empty()) {
        const double eRef = std::max(kinetic - 0.5 * s0 * length, 0.5 * kinetic);
        const double pBetaGuess = eRef * (eRef + 2.0 * massEv) / (eRef + massEv);
        const double xRad = length / t.radiationLength;
        const double betaSq = eRef * (eRef + 2.0 * massEv) / ((eRef + massEv) * (eRef + massEv));
        const double guess = 13.6e6 / pBetaGuess * q * std::sqrt(xRad) * std::max(0.25, 1.0 + 0.038 * std::log(std::max(xRad * q * q / betaSq, 1.0e-12)));
        plan = planScattering(t, z, massEv, kinetic, length, guess);
        if (plan.active) {
            const double hardLength = -std::log(std::max(prn(seed), 1.0e-300)) / plan.hardRate;
            if (hardLength < length) {
                length = hardLength;
                hard = true;
            }
        }
    }
    const double mid = kinetic - 0.5 * s0 * length;
    double loss;
    bool ends = false;
    if (mid <= low) {
        length = std::min(length, kinetic / s0);
        loss = kinetic;
        ends = true;
        hard = false;
    } else {
        loss = ionStoppingPower(t, z, massEv, mid) * length;
        if (loss >= kinetic) {
            loss = kinetic;
            ends = true;
            hard = false;
        }
    }
    if (!ends) {
        const double variance = 2.0 * kTwoPiMc2Re2 * kMassElectronEv * t.electronDensity * q * q * length;
        const double sd = std::sqrt(std::max(0.0, variance));
        if (sd > 0.0) {
            const double g = std::sqrt(-2.0 * std::log(std::max(prn(seed), 1.0e-300))) * std::cos(2.0 * kPi * prn(seed));
            loss = std::clamp(loss + sd * g, 0.0, std::min(kinetic, 3.0 * loss + 3.0 * sd));
        }
    }
    const double e0 = kinetic;
    r += u * length;
    step.length = length;
    kinetic -= loss;
    step.deposit = loss;
    if (ends || kinetic <= low) {
        step.deposit += kinetic;
        kinetic = 0.0;
        step.stopped = true;
        return step;
    }
    const double em = 0.5 * (e0 + kinetic);
    const double pBeta = em * (em + 2.0 * massEv) / (em + massEv);
    const double beta2 = em * (em + 2.0 * massEv) / ((em + massEv) * (em + massEv));
    double th0;
    if (plan.active) {
        th0 = std::sqrt(std::max(length * plan.softRate, 0.0));
    } else {
        const double x = length / t.radiationLength;
        const double factor = 1.0 + 0.038 * std::log(std::max(x * q * q / beta2, 1.0e-12));
        th0 = 13.6e6 / pBeta * q * std::sqrt(x) * std::max(0.25, factor);
    }
    if (th0 > 0.0) {
        const double theta = std::min(std::sqrt(-2.0 * std::log(std::max(prn(seed), 1.0e-300))) * th0, kPi);
        u = rotateDirection(u, std::cos(theta), 2.0 * kPi * prn(seed));
    }
    if (hard) {
        double recoil = 0.0;
        hardScatter(t, plan, z, massEv, kinetic, u, seed, recoil);
        step.deposit += recoil;
        if (kinetic <= low) {
            step.deposit += kinetic;
            kinetic = 0.0;
            step.stopped = true;
        }
    }
    return step;
}

}
