#pragma once

#include <vector>

#include "core/Math.h"
#include "model/Project.h"

namespace keff::outline {

struct Segment {
    Vec3 a;
    Vec3 b;
};

std::vector<Segment> featureEdges(const Project& project, double time, double creaseDegrees = 30.0);
std::vector<Segment> planeSection(const Project& project, double time, int axis, double coordinate);
std::vector<Segment> clipToHalfSpace(const std::vector<Segment>& segments, int axis, double position, bool keepUpper);

}
