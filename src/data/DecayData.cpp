#include "data/DecayData.h"

#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
#include <QSettings>
#include <QXmlStreamReader>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>

static void initDecayResources() { Q_INIT_RESOURCE(decay); }

namespace keff {

namespace {

std::vector<double> parseNumbers(const QString& text) {
    std::vector<double> out;
    const QStringList parts = text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    out.reserve(static_cast<std::size_t>(parts.size()));
    for (const QString& s : parts) out.push_back(s.toDouble());
    return out;
}

}

double EmissionSpectrum::yield() const {
    const std::size_t n = x.size();
    if (n == 0 || p.size() < n) return 0.0;
    double sum = 0.0;
    if (discrete) {
        for (std::size_t i = 0; i < n; ++i) sum += p[i];
    } else {
        for (std::size_t i = 0; i + 1 < n; ++i) sum += (x[i + 1] - x[i]) * p[i];
    }
    return sum;
}

double EmissionSpectrum::sample(double xiBin, double xiPosition) const {
    const std::size_t n = x.size();
    if (n == 0) return 0.0;
    const double total = yield();
    double target = xiBin * total;
    if (discrete) {
        double sum = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            sum += p[i];
            if (target <= sum) return x[i];
        }
        return x[n - 1];
    }
    double sum = 0.0;
    for (std::size_t i = 0; i + 1 < n; ++i) {
        const double w = (x[i + 1] - x[i]) * p[i];
        sum += w;
        if (target <= sum) return x[i] + xiPosition * (x[i + 1] - x[i]);
    }
    return x[n - 1];
}

double DecayNuclide::lambda() const { return halfLife > 0.0 ? std::log(2.0) / halfLife : 0.0; }

const EmissionSpectrum* DecayNuclide::spectrum(const QString& particle) const {
    const auto it = sources.find(particle);
    return it == sources.end() || it->second.empty() ? nullptr : &it->second;
}

double DecayNuclide::yieldPerDecay(const QString& particle) const {
    const EmissionSpectrum* s = spectrum(particle);
    return s && lambda() > 0.0 ? s->yield() / lambda() : 0.0;
}

DecayLibrary& DecayLibrary::instance() {
    static DecayLibrary library;
    return library;
}

bool DecayLibrary::load(const QString& path, QString* error) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("The decay data file %1 could not be opened.").arg(path);
        return false;
    }
    QXmlStreamReader xml(&file);
    std::map<QString, DecayNuclide> parsed;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement() || xml.name() != QLatin1String("nuclide")) continue;
        DecayNuclide nuc;
        nuc.name = xml.attributes().value(QStringLiteral("name")).toString();
        const QString half = xml.attributes().value(QStringLiteral("half_life")).toString();
        if (!half.isEmpty()) nuc.halfLife = half.toDouble();
        nuc.decayEnergy = xml.attributes().value(QStringLiteral("decay_energy")).toDouble();
        while (!(xml.isEndElement() && xml.name() == QLatin1String("nuclide")) && !xml.atEnd()) {
            xml.readNext();
            if (!xml.isStartElement()) continue;
            if (xml.name() == QLatin1String("decay")) {
                DecayMode m;
                m.type = xml.attributes().value(QStringLiteral("type")).toString();
                m.target = xml.attributes().value(QStringLiteral("target")).toString();
                const QString br = xml.attributes().value(QStringLiteral("branching_ratio")).toString();
                m.branching = br.isEmpty() ? 1.0 : br.toDouble();
                nuc.modes.push_back(m);
            } else if (xml.name() == QLatin1String("source")) {
                const QString type = xml.attributes().value(QStringLiteral("type")).toString();
                const QString particle = xml.attributes().value(QStringLiteral("particle")).toString();
                const QString interpolation = xml.attributes().value(QStringLiteral("interpolation")).toString();
                QString params;
                while (!(xml.isEndElement() && xml.name() == QLatin1String("source")) && !xml.atEnd()) {
                    xml.readNext();
                    if (xml.isStartElement() && xml.name() == QLatin1String("parameters")) params = xml.readElementText();
                }
                const std::vector<double> values = parseNumbers(params);
                if (values.size() < 2 || values.size() % 2 != 0) continue;
                if (type == QLatin1String("tabular") && interpolation != QLatin1String("histogram")) continue;
                EmissionSpectrum s;
                s.discrete = type == QLatin1String("discrete");
                const std::size_t m = values.size() / 2;
                s.x.assign(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(m));
                s.p.assign(values.begin() + static_cast<std::ptrdiff_t>(m), values.end());
                nuc.sources[particle] = std::move(s);
            } else {
                xml.skipCurrentElement();
            }
        }
        const QString key = nuc.name;
        parsed[key] = std::move(nuc);
    }
    if (xml.hasError() || parsed.empty()) {
        if (error) *error = QStringLiteral("The decay data file %1 is not a readable depletion chain.").arg(path);
        return false;
    }
    nuclides_ = std::move(parsed);
    path_ = path;
    return true;
}

bool DecayLibrary::loadDefault(QString* error) {
    if (loaded()) return true;
    initDecayResources();
    QStringList candidates;
    const QByteArray env = qgetenv("KEFF_CHAIN");
    if (!env.isEmpty()) candidates << QString::fromUtf8(env);
    candidates << QSettings().value(QStringLiteral("decay/chain")).toString();
    candidates << QStringLiteral(":/data/decay/decay_chain.xml");
    QString last;
    for (const QString& c : candidates) {
        if (c.isEmpty()) continue;
        if (QFile::exists(c) && load(c, &last)) return true;
    }
    if (error) *error = last.isEmpty() ? QStringLiteral("No decay data file was found. Set one in Settings or use tools/fetch_chain.sh.") : last;
    return false;
}

const DecayNuclide* DecayLibrary::find(const QString& name) const {
    const auto it = nuclides_.find(name);
    return it == nuclides_.end() ? nullptr : &it->second;
}

DecayChain DecayChain::build(const DecayLibrary& library, const QString& parent) {
    DecayChain chain;
    std::map<QString, int> index;
    std::vector<QString> queue{parent};
    index[parent] = 0;
    chain.names.push_back(parent);
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const DecayNuclide* nuc = library.find(queue[head]);
        if (!nuc || nuc->stable()) continue;
        for (const DecayMode& m : nuc->modes) {
            if (m.target.isEmpty() || m.target == nuc->name) continue;
            if (index.count(m.target)) continue;
            index[m.target] = static_cast<int>(chain.names.size());
            chain.names.push_back(m.target);
            queue.push_back(m.target);
        }
    }
    const std::size_t n = chain.names.size();
    chain.nuclide.assign(n, nullptr);
    chain.lambda.assign(n, 0.0);
    chain.feeds.assign(n, {});
    for (std::size_t i = 0; i < n; ++i) {
        const DecayNuclide* nuc = library.find(chain.names[i]);
        chain.nuclide[i] = nuc;
        if (!nuc || nuc->stable()) continue;
        chain.lambda[i] = nuc->lambda();
        for (const DecayMode& m : nuc->modes) {
            if (m.target.isEmpty() || m.target == nuc->name) continue;
            chain.feeds[i].push_back({index[m.target], chain.lambda[i] * m.branching});
        }
    }
    return chain;
}

int DecayChain::indexOf(const QString& name) const {
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i] == name) return static_cast<int>(i);
    return -1;
}

std::vector<double> DecayChain::evolve(const std::vector<double>& atoms, double seconds) const {
    const std::size_t n = names.size();
    if (seconds <= 0.0) return atoms;
    using C = std::complex<double>;
    std::vector<double> matrix(n * n, 0.0);
    for (std::size_t i = 0; i < n; ++i) {
        matrix[i * n + i] -= lambda[i] * seconds;
        for (const auto& f : feeds[i]) matrix[static_cast<std::size_t>(f.first) * n + i] += f.second * seconds;
    }
    std::vector<double> y = atoms;
    const auto& alpha = cramAlpha();
    const auto& theta = cramTheta();
    std::vector<C> a(n * n), b(n);
    for (std::size_t k = 0; k < alpha.size(); ++k) {
        for (std::size_t i = 0; i < n * n; ++i) a[i] = matrix[i];
        for (std::size_t i = 0; i < n; ++i) {
            a[i * n + i] -= theta[k];
            b[i] = y[i];
        }
        for (std::size_t col = 0; col < n; ++col) {
            std::size_t pivot = col;
            for (std::size_t r = col + 1; r < n; ++r)
                if (std::abs(a[r * n + col]) > std::abs(a[pivot * n + col])) pivot = r;
            if (pivot != col) {
                for (std::size_t c = 0; c < n; ++c) std::swap(a[col * n + c], a[pivot * n + c]);
                std::swap(b[col], b[pivot]);
            }
            const C diag = a[col * n + col];
            for (std::size_t r = col + 1; r < n; ++r) {
                const C f = a[r * n + col] / diag;
                if (f == C(0.0)) continue;
                for (std::size_t c = col; c < n; ++c) a[r * n + c] -= f * a[col * n + c];
                b[r] -= f * b[col];
            }
        }
        for (std::size_t ri = n; ri-- > 0;) {
            C sum = b[ri];
            for (std::size_t c = ri + 1; c < n; ++c) sum -= a[ri * n + c] * b[c];
            b[ri] = sum / a[ri * n + ri];
        }
        for (std::size_t i = 0; i < n; ++i) y[i] += 2.0 * (alpha[k] * b[i]).real();
    }
    for (double& v : y) v *= cramAlpha0();
    return y;
}

std::vector<double> DecayChain::activities(const std::vector<double>& atoms) const {
    std::vector<double> out(atoms.size());
    for (std::size_t i = 0; i < atoms.size(); ++i) out[i] = lambda[i] * atoms[i];
    return out;
}

}
