#pragma once

#include <QString>

#include "model/Project.h"

namespace keff {

struct Capabilities {
    bool motion = false;
    bool timeFunction = false;
    bool decay = false;
    bool inactiveBatches = false;
    bool timeRange = false;
    bool playback = false;

    static Capabilities of(const Project& p) {
        Capabilities c;
        c.motion = p.mode != SimMode::SteadyState;
        c.timeFunction = p.mode != SimMode::SteadyState;
        c.decay = p.mode == SimMode::Transient;
        c.inactiveBatches = p.mode == SimMode::Eigenvalue;
        c.timeRange = p.isTimeDependent();
        c.playback = p.hasMotion() || p.hasTimedSource() || p.mode == SimMode::Transient;
        return c;
    }
};

inline QString motionUnavailableReason() {
    return QStringLiteral("Moving parts require a Transient or Eigenvalue project. Steady State projects have no time dependence.");
}
inline QString timeFunctionUnavailableReason() {
    return QStringLiteral("Start and stop times require a Transient or Eigenvalue project.");
}
inline QString decayUnavailableReason() {
    return QStringLiteral("Radioactive decay is followed only in Transient projects.");
}
inline QString inactiveUnavailableReason() {
    return QStringLiteral("Inactive batches converge the fission source and apply only to Eigenvalue projects.");
}
inline QString timeRangeUnavailableReason() {
    return QStringLiteral("The time range applies to time-dependent projects: Transient projects, or any project with moving parts or timed sources.");
}

}
