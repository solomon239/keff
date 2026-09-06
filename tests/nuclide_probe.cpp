#include <chrono>
#include <cstdio>

#include "transport/NuclideData.h"

using namespace keff::transport;

int main(int argc, char** argv) {
    const std::string path = argv[1];
    const std::string name = argv[2];
    const auto t0 = std::chrono::steady_clock::now();
    auto nuc = Nuclide::load(path, name, 293.6);
    const auto t1 = std::chrono::steady_clock::now();
    std::printf("%s loaded in %.2f s: A=%d awr=%.4f kT=%.6f eV fissionable=%d nPrecursor=%d reactions=%zu inelastic=%zu\n", name.c_str(),
                std::chrono::duration<double>(t1 - t0).count(), nuc->massNumber, nuc->awr, nuc->kT, int(nuc->fissionable), nuc->nPrecursor,
                nuc->reactions.size(), nuc->inelasticReactions.size());
    std::printf("%12s %12s %12s %12s %12s %12s %8s\n", "E (eV)", "total", "elastic", "absorption", "fission", "nu", "urr");
    for (double e : {1e-5, 0.0253, 1.0, 100.0, 5e3, 1e5, 1e6, 2e6, 5e6, 14e6}) {
        MicroXs m;
        nuc->calculateXs(e, 12345, 0, m);
        std::printf("%12.4e %12.5f %12.5f %12.5f %12.5f %12.5f %8d\n", e, m.total, nuc->elasticXs(m), m.absorption, m.fission,
                    nuc->fissionable ? nuc->nu(e, EmissionMode::Total) : 0.0, int(m.useUrr));
    }
    if (nuc->fissionable) {
        std::uint64_t seed = initSeed(1, 1);
        const ReactionData& rx = nuc->reactions[static_cast<std::size_t>(nuc->fissionReactions[0])];
        double sum = 0.0, mu = 0.0;
        const int n = 200000;
        for (int i = 0; i < n; ++i) {
            double eo, m;
            rx.products[0].sample(1.0e6, eo, m, &seed);
            sum += eo;
            mu += m;
        }
        std::printf("fission neutron mean energy at 1 MeV incident: %.4f MeV (expect ~2.0), mean mu %.4f\n", sum / n / 1e6, mu / n);
    }
    return 0;
}
