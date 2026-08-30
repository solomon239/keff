#include "transport/charged/ReactionPhysics.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "transport/Rng.h"
#include "transport/charged/ElectronPhysics.h"

static void initChargedResources() { Q_INIT_RESOURCE(charged); }

namespace keff::transport::charged {

namespace {

const char* const kSpeciesKeys[6] = {"n", "p", "d", "t", "h", "a"};

ReactionLibrary load(const char* path) {
    QFile f(QString::fromUtf8(path));
    if (!f.open(QIODevice::ReadOnly)) throw std::runtime_error("the bundled reaction data could not be opened");
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    ReactionLibrary lib;
    for (const QJsonValue& v : root["energy"].toArray()) lib.energy.push_back(v.toDouble() * 1.0e6);
    const QJsonObject targets = root["targets"].toObject();
    for (auto it = targets.begin(); it != targets.end(); ++it) {
        ReactionTarget target;
        {
            const std::string key = it.key().toStdString();
            const std::size_t k = key.find_first_of("0123456789");
            target.massNumber = k == std::string::npos ? 0.0 : std::atof(key.c_str() + k);
        }
        for (const QJsonValue& e : it.value().toObject()["gamma"].toArray()) {
            std::vector<float> q;
            for (const QJsonValue& x : e.toArray()) q.push_back(static_cast<float>(x.toDouble() * 1.0e6));
            target.gamma.push_back(std::move(q));
        }
        for (const QJsonValue& x : it.value().toObject()["gm"].toArray()) target.gammaMultiplicity.push_back(static_cast<float>(x.toDouble()));
        for (const QJsonValue& cv : it.value().toObject()["channels"].toArray()) {
            const QJsonObject c = cv.toObject();
            ReactionChannel ch;
            const QString code = c["code"].toString();
            for (int i = 0; i < 6; ++i) ch.counts[i] = code.mid(i, 1).toInt();
            ch.q = c["q"].toDouble() * 1.0e6;
            for (const QJsonValue& x : c["xs"].toArray()) ch.xs.push_back(x.toDouble() * 1.0e-27);
            const QJsonObject sp = c["spectra"].toObject();
            for (int i = 0; i < 6; ++i) {
                const QJsonArray perEnergy = sp[QString::fromUtf8(kSpeciesKeys[i])].toArray();
                for (const QJsonValue& e : perEnergy) {
                    std::vector<float> q;
                    for (const QJsonValue& x : e.toArray()) q.push_back(static_cast<float>(x.toDouble() * 1.0e6));
                    ch.spectra[i].push_back(std::move(q));
                }
            }
            target.channels.push_back(std::move(ch));
        }
        lib.targets[it.key().toStdString()] = std::move(target);
    }
    return lib;
}

std::size_t lower(const std::vector<double>& grid, double e) {
    const std::size_t i = static_cast<std::size_t>(std::upper_bound(grid.begin(), grid.end(), e) - grid.begin());
    return i == 0 ? 0 : i - 1;
}

}

const ReactionLibrary& reactionLibrary(bool alpha) {
    initChargedResources();
    static const ReactionLibrary a = load(":/charged/reactions_alpha.json");
    static const ReactionLibrary p = load(":/charged/reactions_proton.json");
    return alpha ? a : p;
}

std::unique_ptr<ReactionTables> buildReactionTables(const std::vector<std::pair<std::string, double>>& nuclides) {
    auto t = std::make_unique<ReactionTables>();
    bool any = false;
    for (int k = 0; k < 2; ++k) {
        const ReactionLibrary& lib = reactionLibrary(k == 1);
        t->energy[k] = lib.energy;
        for (const auto& [name, density] : nuclides) {
            const auto it = lib.targets.find(name);
            if (it == lib.targets.end() || density <= 0.0) continue;
            t->components[k].push_back({&it->second, density});
            any = true;
        }
        t->macroscopic[k].assign(lib.energy.size(), 0.0);
        for (std::size_t i = 0; i < lib.energy.size(); ++i)
            for (const ReactionComponent& c : t->components[k])
                for (const ReactionChannel& ch : c.target->channels) t->macroscopic[k][i] += c.atomDensity * 1.0e24 * ch.xs[i];
    }
    if (!any) return nullptr;
    return t;
}

double reactionMacroscopic(const ReactionTables& t, bool alpha, double energy) {
    const std::vector<double>& m = t.macroscopic[alpha ? 1 : 0];
    const std::vector<double>& g = t.energy[alpha ? 1 : 0];
    if (m.empty() || energy < g.front() || energy > g.back()) return 0.0;
    const std::size_t i = std::min(lower(g, energy), g.size() - 2);
    const double f = (energy - g[i]) / (g[i + 1] - g[i]);
    return m[i] * (1.0 - f) + m[i + 1] * f;
}

double neutronMacroscopic(const ReactionTables& t, bool alpha, double energy) {
    const std::vector<double>& g = t.energy[alpha ? 1 : 0];
    if (t.macroscopic[alpha ? 1 : 0].empty() || energy < g.front() || energy > g.back()) return 0.0;
    const std::size_t i = std::min(lower(g, energy), g.size() - 2);
    const double f = (energy - g[i]) / (g[i + 1] - g[i]);
    double sum = 0.0;
    for (const ReactionComponent& c : t.components[alpha ? 1 : 0])
        for (const ReactionChannel& ch : c.target->channels) sum += c.atomDensity * 1.0e24 * ch.counts[0] * (ch.xs[i] * (1.0 - f) + ch.xs[i + 1] * f);
    return sum;
}

ReactionOutcome sampleReaction(const ReactionTables& t, bool alpha, double energy, const Vec3& direction, std::uint64_t* seed) {
    ReactionOutcome out;
    const int k = alpha ? 1 : 0;
    const std::vector<double>& g = t.energy[k];
    const std::size_t i = std::min(lower(g, energy), g.size() - 2);
    const double f = (energy - g[i]) / (g[i + 1] - g[i]);
    const std::size_t grid = prn(seed) < f ? i + 1 : i;
    double total = 0.0;
    struct Option {
        const ReactionChannel* channel;
        const ReactionTarget* target;
        double weight;
    };
    std::vector<Option> options;
    for (const ReactionComponent& c : t.components[k])
        for (const ReactionChannel& ch : c.target->channels) {
            const double w = c.atomDensity * (ch.xs[i] * (1.0 - f) + ch.xs[i + 1] * f);
            if (w <= 0.0) continue;
            total += w;
            options.push_back({&ch, c.target, w});
        }
    if (options.empty()) return out;
    double pick = prn(seed) * total;
    Option chosen = options.back();
    for (const Option& o : options) {
        if (pick <= o.weight) {
            chosen = o;
            break;
        }
        pick -= o.weight;
    }
    const ReactionChannel& ch = *chosen.channel;
    out.q = ch.q;
    const double available = energy + ch.q;
    static const double kMass[6] = {939.565421e6, 938.272088e6, 1875.612945e6, 2808.921e6, 2808.391e6, 3727.379378e6};
    static const int kNumber[6] = {1, 1, 2, 3, 3, 4};
    const double projectileMass = alpha ? kMass[5] : kMass[1];
    const double pIn = std::sqrt(energy * (energy + 2.0 * projectileMass));
    double residual = chosen.target->massNumber + (alpha ? 4 : 1);
    for (int s = 0; s < 6; ++s) residual -= ch.counts[s] * kNumber[s];
    const double residualMass = std::max(residual, 1.0) * 931.49410242e6;
    std::vector<Ejectile> best;
    double recoil = 0.0;
    double ejectileSum = 0.0;
    for (int attempt = 0; attempt < 220; ++attempt) {
        std::vector<Ejectile> trial;
        double sum = 0.0;
        for (int s = 0; s < 6; ++s) {
            for (int n = 0; n < ch.counts[s]; ++n) {
                double e = 0.0;
                if (grid < ch.spectra[s].size() && !ch.spectra[s][grid].empty()) {
                    const std::vector<float>& q = ch.spectra[s][grid];
                    const double x = prn(seed) * q.size();
                    const std::size_t b = std::min(static_cast<std::size_t>(x), q.size() - 1);
                    const double lo = b == 0 ? 0.0 : 0.5 * (q[b - 1] + q[b]);
                    const double hi = b + 1 == q.size() ? q[b] : 0.5 * (q[b] + q[b + 1]);
                    e = lo + (hi - lo) * (x - static_cast<double>(b));
                }
                const double cosT = 2.0 * prn(seed) - 1.0;
                trial.push_back({static_cast<ReactionSpecies>(s), e, rotateDirection({0.0, 0.0, 1.0}, cosT, 2.0 * kPi * prn(seed))});
                sum += e;
            }
        }
        if (attempt >= 200) {
            const double scale = std::pow(0.9, attempt - 199);
            for (Ejectile& e : trial) e.energy *= scale;
            sum *= scale;
        }
        Vec3 momentum = direction * pIn;
        for (const Ejectile& e : trial) {
            const double m = kMass[static_cast<int>(e.species)];
            momentum = momentum - e.u * std::sqrt(e.energy * (e.energy + 2.0 * m));
        }
        const double r = (momentum.x * momentum.x + momentum.y * momentum.y + momentum.z * momentum.z) / (2.0 * residualMass);
        if (sum + r <= available || attempt == 219) {
            best = trial;
            recoil = r;
            ejectileSum = sum;
            break;
        }
    }
    double budget = std::max(0.0, available - ejectileSum - recoil);
    if (ejectileSum + recoil > available) {
        recoil = std::max(0.0, available - ejectileSum);
        budget = 0.0;
    }
    out.ejectiles = best;
    out.deposit = recoil;
    if (budget > 0.0) {
        const double m = grid < chosen.target->gammaMultiplicity.size() ? chosen.target->gammaMultiplicity[grid] : 0.0;
        int n = static_cast<int>(std::floor(m)) + (prn(seed) < m - std::floor(m) ? 1 : 0);
        const bool have = grid < chosen.target->gamma.size() && !chosen.target->gamma[grid].empty();
        if (n > 0 && have) {
            const std::vector<float>& q = chosen.target->gamma[grid];
            std::vector<double> energies;
            double sum = 0.0;
            for (int j = 0; j < n; ++j) {
                const double x = prn(seed) * q.size();
                const std::size_t b = std::min(static_cast<std::size_t>(x), q.size() - 1);
                const double lo = b == 0 ? 0.0 : 0.5 * (q[b - 1] + q[b]);
                const double hi = b + 1 == q.size() ? q[b] : 0.5 * (q[b] + q[b + 1]);
                energies.push_back(std::max(lo + (hi - lo) * (x - static_cast<double>(b)), 1.0));
                sum += energies.back();
            }
            for (double e : energies) {
                const double scaled = e * budget / sum;
                if (scaled < 1.0e3) {
                    out.deposit += scaled;
                    continue;
                }
                const double cosT = 2.0 * prn(seed) - 1.0;
                out.ejectiles.push_back({ReactionSpecies::Gamma, scaled, rotateDirection({0.0, 0.0, 1.0}, cosT, 2.0 * kPi * prn(seed))});
            }
        } else {
            out.deposit += budget;
        }
    }
    return out;
}

}
