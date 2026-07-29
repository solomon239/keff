#pragma once

#include "core/Math.h"

namespace keff {

enum class SurfaceType { Plane, Sphere, Cylinder, Cone };

struct Surface {
    SurfaceType type = SurfaceType::Plane;
    Vec3 origin;
    Vec3 axis{0.0, 0.0, 1.0};
    double coefficient = 0.0;

    static Surface plane(const Vec3& normal, double offset);
    static Surface sphere(const Vec3& center, double radius);
    static Surface cylinder(const Vec3& point, const Vec3& axis, double radius);
    static Surface cone(const Vec3& apex, const Vec3& axis, double tanSquared);

    double evaluate(const Vec3& r) const;
    double distance(const Vec3& r, const Vec3& u, bool coincident) const;
    Vec3 normal(const Vec3& r) const;
    Surface transformed(const Affine& transform) const;
};

}
