#include "data/DoseData.h"

#include <QFile>
#include <algorithm>
#include <cmath>

static void initDoseResources() { Q_INIT_RESOURCE(keff); }

namespace keff {

QStringList DoseTable::geometries() {
    return {QStringLiteral("AP"), QStringLiteral("PA"), QStringLiteral("LLAT"), QStringLiteral("RLAT"), QStringLiteral("ROT"), QStringLiteral("ISO")};
}

bool DoseTable::parse(const QByteArray& text, DoseTable* table) {
    table->energyMeV_.clear();
    for (auto& v : table->values_) v.clear();
    bool header = false;
    for (const QByteArray& raw : text.split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line.isEmpty()) continue;
        if (!header) {
            header = line.startsWith("Energy");
            continue;
        }
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() < 7) return false;
        bool ok = true;
        const double e = parts[0].toDouble(&ok);
        if (!ok || e <= 0.0) return false;
        double row[6];
        for (int i = 0; i < 6; ++i) {
            row[i] = parts[static_cast<qsizetype>(i + 1)].toDouble(&ok);
            if (!ok || row[i] < 0.0) return false;
        }
        if (!table->energyMeV_.empty() && e <= table->energyMeV_.back()) return false;
        table->energyMeV_.push_back(e);
        for (int i = 0; i < 6; ++i) table->values_[i].push_back(row[i]);
    }
    return header && table->energyMeV_.size() >= 2;
}

const DoseTable* DoseTable::forParticle(const QString& particle) {
    initDoseResources();
    static const DoseTable neutron = [] {
        DoseTable t;
        QFile f(QStringLiteral(":/data/icrp116/neutrons.txt"));
        if (!f.open(QIODevice::ReadOnly) || !parse(f.readAll(), &t)) t = DoseTable{};
        return t;
    }();
    static const DoseTable photon = [] {
        DoseTable t;
        QFile f(QStringLiteral(":/data/icrp116/photons.txt"));
        if (!f.open(QIODevice::ReadOnly) || !parse(f.readAll(), &t)) t = DoseTable{};
        return t;
    }();
    const DoseTable* table = nullptr;
    if (particle == QLatin1String("Neutron")) table = &neutron;
    else if (particle == QLatin1String("Photon")) table = &photon;
    return table && table->size() >= 2 ? table : nullptr;
}

double DoseTable::minEnergyEv() const { return energyMeV_.front() * 1e6; }

double DoseTable::maxEnergyEv() const { return energyMeV_.back() * 1e6; }

double DoseTable::coefficient(int geometry, double energyEv) const {
    const double e = energyEv * 1e-6;
    if (e < energyMeV_.front() || e > energyMeV_.back()) return 0.0;
    const std::vector<double>& v = values_[static_cast<std::size_t>(geometry)];
    const auto it = std::upper_bound(energyMeV_.begin(), energyMeV_.end(), e);
    std::size_t hi = static_cast<std::size_t>(it - energyMeV_.begin());
    if (hi >= energyMeV_.size()) hi = energyMeV_.size() - 1;
    const std::size_t lo = hi - 1;
    const double f = std::log(e / energyMeV_[lo]) / std::log(energyMeV_[hi] / energyMeV_[lo]);
    if (v[lo] <= 0.0 || v[hi] <= 0.0) return v[lo] + f * (v[hi] - v[lo]);
    return std::exp(std::log(v[lo]) + f * (std::log(v[hi]) - std::log(v[lo])));
}

}
