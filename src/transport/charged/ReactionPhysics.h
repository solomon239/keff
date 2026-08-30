#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/Math.h"

namespace keff::transport::charged {

enum class ReactionSpecies { Neutron = 0, Proton = 1, Deuteron = 2, Triton = 3, Helium3 = 4, Alpha = 5, Gamma = 6 };

struct ReactionChannel {
    int counts[6] = {0, 0, 0, 0, 0, 0};
    double q = 0.0;
    std::vector<double> xs;
    std::vector<std::vector<float>> spectra[6];
};

struct ReactionTarget {
    double massNumber = 0.0;
    std::vector<std::vector<float>> gamma;
    std::vector<float> gammaMultiplicity;
    std::vector<ReactionChannel> channels;
};

struct ReactionLibrary {
    std::vector<double> energy;
    std::map<std::string, ReactionTarget> targets;
};

const ReactionLibrary& reactionLibrary(bool alpha);

struct ReactionComponent {
    const ReactionTarget* target = nullptr;
    double atomDensity = 0.0;
};

struct ReactionTables {
    std::vector<double> energy[2];
    std::vector<ReactionComponent> components[2];
    std::vector<double> macroscopic[2];
    std::vector<std::vector<double>> channelWeight[2];
};

std::unique_ptr<ReactionTables> buildReactionTables(const std::vector<std::pair<std::string, double>>& nuclides);

struct Ejectile {
    ReactionSpecies species = ReactionSpecies::Neutron;
    double energy = 0.0;
    Vec3 u;
};

struct ReactionOutcome {
    std::vector<Ejectile> ejectiles;
    double q = 0.0;
    double deposit = 0.0;
};

double reactionMacroscopic(const ReactionTables& t, bool alpha, double energy);
double neutronMacroscopic(const ReactionTables& t, bool alpha, double energy);
ReactionOutcome sampleReaction(const ReactionTables& t, bool alpha, double energy, const Vec3& direction, std::uint64_t* seed);

}
