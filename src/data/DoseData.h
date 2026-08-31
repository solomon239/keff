#pragma once

#include <QString>
#include <QStringList>
#include <vector>

namespace keff {

class DoseTable {
public:
    static const DoseTable* forParticle(const QString& particle);
    static QStringList geometries();

    double coefficient(int geometry, double energyEv) const;
    double minEnergyEv() const;
    double maxEnergyEv() const;
    std::size_t size() const { return energyMeV_.size(); }
    double energyMeV(std::size_t i) const { return energyMeV_[i]; }
    double tabulated(int geometry, std::size_t i) const { return values_[static_cast<std::size_t>(geometry)][i]; }

    static bool parse(const QByteArray& text, DoseTable* table);

private:
    std::vector<double> energyMeV_;
    std::vector<double> values_[6];
};

}
