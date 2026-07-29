#include "geometry/Surface.h"

namespace keff {

namespace {

double quadraticDistance(double a, double k, double c, bool coincident) {
    if (a == 0.0) {
        if (coincident || std::abs(c) < kCoincident || k == 0.0) return kInf;
        const double d = -c / (2.0 * k);
        return d > 0.0 ? d : kInf;
    }
    const double quad = k * k - a * c;
    if (quad < 0.0) return kInf;
    const double root = std::sqrt(quad);
    double d;
    if (coincident || std::abs(c) < kCoincident) {
        d = k >= 0.0 ? (-k - root) / a : (-k + root) / a;
        if (a > 0.0 && k >= 0.0) return kInf;
    } else {
        d = (-k - root) / a;
        const double b = (-k + root) / a;
        if (d < 0.0) {
            if (b > 0.0) d = b;
        } else if (b > 0.0 && b < d) {
            d = b;
        }
    }
    return d <= 0.0 ? kInf : d;
}

}

Surface Surface::plane(const Vec3& normal, double offset) {
    Surface s;
    s.type = SurfaceType::Plane;
    const double n = normal.norm();
    s.axis = normal / n;
    s.coefficient = offset / n;
    return s;
}

Surface Surface::sphere(const Vec3& center, double radius) {
    Surface s;
    s.type = SurfaceType::Sphere;
    s.origin = center;
    s.coefficient = radius;
    return s;
}

Surface Surface::cylinder(const Vec3& point, const Vec3& axis, double radius) {
    Surface s;
    s.type = SurfaceType::Cylinder;
    s.origin = point;
    s.axis = axis.normalized();
    s.coefficient = radius;
    return s;
}

Surface Surface::cone(const Vec3& apex, const Vec3& axis, double tanSquared) {
    Surface s;
    s.type = SurfaceType::Cone;
    s.origin = apex;
    s.axis = axis.normalized();
    s.coefficient = tanSquared;
    return s;
}

double Surface::evaluate(const Vec3& r) const {
    switch (type) {
    case SurfaceType::Plane:
        return axis.dot(r) - coefficient;
    case SurfaceType::Sphere:
        return (r - origin).norm2() - coefficient * coefficient;
    case SurfaceType::Cylinder: {
        const Vec3 v = r - origin;
        const double along = v.dot(axis);
        return v.norm2() - along * along - coefficient * coefficient;
    }
    case SurfaceType::Cone: {
        const Vec3 v = r - origin;
        const double along = v.dot(axis);
        return v.norm2() - along * along - coefficient * along * along;
    }
    }
    return 0.0;
}

double Surface::distance(const Vec3& r, const Vec3& u, bool coincident) const {
    switch (type) {
    case SurfaceType::Plane: {
        const double f = axis.dot(r) - coefficient;
        const double projection = axis.dot(u);
        if (coincident || std::abs(f) < kCoincident || projection == 0.0) return kInf;
        const double d = -f / projection;
        return d < 0.0 ? kInf : d;
    }
    case SurfaceType::Sphere: {
        const Vec3 v = r - origin;
        return quadraticDistance(1.0, v.dot(u), v.norm2() - coefficient * coefficient, coincident);
    }
    case SurfaceType::Cylinder: {
        const Vec3 v = r - origin;
        const Vec3 vp = v - axis * v.dot(axis);
        const Vec3 up = u - axis * u.dot(axis);
        return quadraticDistance(up.norm2(), up.dot(vp), vp.norm2() - coefficient * coefficient, coincident);
    }
    case SurfaceType::Cone: {
        const Vec3 v = r - origin;
        const double va = v.dot(axis);
        const double ua = u.dot(axis);
        const Vec3 vp = v - axis * va;
        const Vec3 up = u - axis * ua;
        const double a = up.norm2() - coefficient * ua * ua;
        const double k = up.dot(vp) - coefficient * ua * va;
        const double c = vp.norm2() - coefficient * va * va;
        return quadraticDistance(a, k, c, coincident);
    }
    }
    return kInf;
}

Vec3 Surface::normal(const Vec3& r) const {
    switch (type) {
    case SurfaceType::Plane:
        return axis;
    case SurfaceType::Sphere:
        return (r - origin).normalized();
    case SurfaceType::Cylinder: {
        const Vec3 v = r - origin;
        return (v - axis * v.dot(axis)).normalized();
    }
    case SurfaceType::Cone: {
        const Vec3 v = r - origin;
        const double along = v.dot(axis);
        return ((v - axis * along) - axis * (coefficient * along)).normalized();
    }
    }
    return {};
}

Surface Surface::transformed(const Affine& t) const {
    Surface s = *this;
    switch (type) {
    case SurfaceType::Plane: {
        const Vec3 n = t.linear.inverse().transposed() * axis;
        const double scale = n.norm();
        s.axis = n / scale;
        s.coefficient = (coefficient + n.dot(t.translation)) / scale;
        break;
    }
    default:
        s.origin = t.apply(origin);
        s.axis = t.applyDirection(axis).normalized();
        break;
    }
    return s;
}

}
