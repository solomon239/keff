#include <cmath>
#include <cstdio>

#include "app/Outline.h"
#include "model/Project.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%-78s %s\n", what, ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

double total(const std::vector<outline::Segment>& s) {
    double sum = 0.0;
    for (const auto& seg : s) sum += (seg.b - seg.a).norm();
    return sum;
}

Body primitive(Project& p, PrimitiveKind kind, ParamArray params, Vec3 position) {
    Body b;
    b.id = p.newId();
    b.kind = BodyKind::Primitive;
    b.primitive = kind;
    b.params = params;
    b.transform.position = position;
    b.material.components = {{"H1", 100.0}};
    b.material.density = 1.0;
    return b;
}

}

int main() {
    Project p;
    p.bodies.push_back(primitive(p, PrimitiveKind::Cuboid, {20.0, 10.0, 6.0, 0.0}, {0, 0, 0}));

    const auto edges = outline::featureEdges(p, 0.0);
    check(std::abs(total(edges) - 4.0 * (20.0 + 10.0 + 6.0)) < 1e-9, "a 20x10x6 cuboid has twelve feature edges of total length 144");

    const auto section = outline::planeSection(p, 0.0, 2, 3.0);
    check(std::abs(total(section) - 2.0 * (20.0 + 10.0)) < 1e-9, "a mid-height section of the cuboid is a rectangle of perimeter 60");
    check(outline::planeSection(p, 0.0, 2, 7.0).empty(), "a plane above the body gives no section");
    check(std::abs(total(outline::planeSection(p, 0.0, 0, 5.0)) - 2.0 * (10.0 + 6.0)) < 1e-9, "a section across x has perimeter 32");

    const auto clippedUpper = outline::clipToHalfSpace(edges, 2, 3.0, true);
    const auto clippedLower = outline::clipToHalfSpace(edges, 2, 3.0, false);
    check(std::abs(total(clippedUpper) + total(clippedLower) - total(edges)) < 1e-9, "clipping at mid-height keeps all edge length across the two sides");
    check(std::abs(total(clippedUpper) - (4.0 * (20.0 + 10.0) / 2.0 + 4.0 * 3.0)) < 1e-9, "the upper half holds one face outline and the upper halves of four edges");

    Project q;
    q.bodies.push_back(primitive(q, PrimitiveKind::Cylinder, {5.0, 10.0, 0.0, 0.0}, {0, 0, 0}));
    const auto cylEdges = outline::featureEdges(q, 0.0);
    check(!cylEdges.empty(), "a cylinder has crease edges at its two circular rims");
    double longest = 0.0;
    for (const auto& s : cylEdges) longest = std::max(longest, (s.b - s.a).norm());
    check(longest < 5.0, "no smooth side facet of the cylinder is reported as a crease");
    const auto ring = outline::planeSection(q, 0.0, 2, 5.0);
    const double perimeter = total(ring);
    check(perimeter > 0.97 * 2.0 * kPi * 5.0 && perimeter < 1.0001 * 2.0 * kPi * 5.0, "a cylinder section approximates the circle perimeter from below");

    Project h = p;
    h.bodies[0].material.hole = true;
    check(outline::featureEdges(h, 0.0).empty() && outline::planeSection(h, 0.0, 2, 3.0).empty(), "hole bodies are left out of the outlines");

    std::printf(failures == 0 ? "INTERFACE OUTLINE PASSED\n" : "INTERFACE OUTLINE FAILED (%d)\n", failures);
    return failures == 0 ? 0 : 1;
}
