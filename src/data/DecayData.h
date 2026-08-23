#pragma once

#include <QString>
#include <complex>
#include <map>
#include <vector>

namespace keff {

const std::vector<std::complex<double>>& cramAlpha();
const std::vector<std::complex<double>>& cramTheta();
double cramAlpha0();

struct DecayMode {
    QString type;
    QString target;
    double branching = 0.0;
};

struct EmissionSpectrum {
    bool discrete = true;
    std::vector<double> x;
    std::vector<double> p;

    double yield() const;
    double sample(double xiBin, double xiPosition) const;
    bool empty() const { return x.empty(); }
};

struct DecayNuclide {
    QString name;
    double halfLife = -1.0;
    double decayEnergy = 0.0;
    std::vector<DecayMode> modes;
    std::map<QString, EmissionSpectrum> sources;

    bool stable() const { return halfLife <= 0.0; }
    double lambda() const;
    const EmissionSpectrum* spectrum(const QString& particle) const;
    double yieldPerDecay(const QString& particle) const;
};

class DecayLibrary {
public:
    static DecayLibrary& instance();

    bool load(const QString& path, QString* error);
    bool loadDefault(QString* error);
    bool loaded() const { return !nuclides_.empty(); }
    const QString& path() const { return path_; }
    const DecayNuclide* find(const QString& name) const;
    std::size_t size() const { return nuclides_.size(); }

private:
    std::map<QString, DecayNuclide> nuclides_;
    QString path_;
};

class DecayChain {
public:
    static DecayChain build(const DecayLibrary& library, const QString& parent);

    std::vector<QString> names;
    std::vector<const DecayNuclide*> nuclide;
    std::vector<double> lambda;
    std::vector<std::vector<std::pair<int, double>>> feeds;

    int indexOf(const QString& name) const;
    std::vector<double> evolve(const std::vector<double>& atoms, double seconds) const;
    std::vector<double> activities(const std::vector<double>& atoms) const;
};

}
