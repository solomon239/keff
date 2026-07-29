#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace keff {

constexpr double kPi = 3.14159265358979323846;
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kCoincident = 1e-12;

inline double radians(double degrees) { return degrees * kPi / 180.0; }
inline double degrees(double radiansValue) { return radiansValue * 180.0 / kPi; }

struct Vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    double& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
    double operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
    double norm2() const { return dot(*this); }
    double norm() const { return std::sqrt(norm2()); }
    Vec3 normalized() const {
        const double n = norm();
        return n > 0.0 ? *this / n : Vec3{0.0, 0.0, 1.0};
    }
};

inline Vec3 operator*(double s, const Vec3& v) { return v * s; }

struct Mat3 {
    std::array<std::array<double, 3>, 3> m{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};

    static Mat3 identity() { return {}; }
    static Mat3 diagonal(double a, double b, double c) {
        Mat3 r;
        r.m = {{{a, 0, 0}, {0, b, 0}, {0, 0, c}}};
        return r;
    }
    static Mat3 rotationX(double a) {
        Mat3 r;
        const double c = std::cos(a), s = std::sin(a);
        r.m = {{{1, 0, 0}, {0, c, -s}, {0, s, c}}};
        return r;
    }
    static Mat3 rotationY(double a) {
        Mat3 r;
        const double c = std::cos(a), s = std::sin(a);
        r.m = {{{c, 0, s}, {0, 1, 0}, {-s, 0, c}}};
        return r;
    }
    static Mat3 rotationZ(double a) {
        Mat3 r;
        const double c = std::cos(a), s = std::sin(a);
        r.m = {{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
        return r;
    }
    static Mat3 rotationAxisAngle(const Vec3& axis, double a);
    static Mat3 fromEulerDegrees(const Vec3& e) {
        return rotationZ(radians(e.z)) * rotationY(radians(e.y)) * rotationX(radians(e.x));
    }

    Vec3 operator*(const Vec3& v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
                m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    Mat3 operator*(const Mat3& o) const {
        Mat3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j)
                r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
        return r;
    }
    Mat3 transposed() const {
        Mat3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) r.m[i][j] = m[j][i];
        return r;
    }
    double determinant() const {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
               m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
               m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    }
    Mat3 inverse() const {
        const double det = determinant();
        Mat3 r;
        const double id = det != 0.0 ? 1.0 / det : 0.0;
        r.m[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * id;
        r.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * id;
        r.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * id;
        r.m[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) * id;
        r.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * id;
        r.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * id;
        r.m[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) * id;
        r.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * id;
        r.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * id;
        return r;
    }
    Vec3 toEulerDegrees() const {
        const double sinB = std::clamp(-m[2][0], -1.0, 1.0);
        const double b = std::asin(sinB);
        double a, c;
        if (std::abs(sinB) < 0.999999) {
            a = std::atan2(m[2][1], m[2][2]);
            c = std::atan2(m[1][0], m[0][0]);
        } else {
            a = std::atan2(-m[1][2], m[1][1]);
            c = 0.0;
        }
        return {degrees(a), degrees(b), degrees(c)};
    }
};

inline Mat3 Mat3::rotationAxisAngle(const Vec3& axis, double a) {
    const Vec3 k = axis.normalized();
    const double c = std::cos(a), s = std::sin(a), t = 1.0 - c;
    Mat3 r;
    r.m = {{{t * k.x * k.x + c, t * k.x * k.y - s * k.z, t * k.x * k.z + s * k.y},
            {t * k.x * k.y + s * k.z, t * k.y * k.y + c, t * k.y * k.z - s * k.x},
            {t * k.x * k.z - s * k.y, t * k.y * k.z + s * k.x, t * k.z * k.z + c}}};
    return r;
}

struct Affine {
    Mat3 linear;
    Vec3 translation;

    Vec3 apply(const Vec3& p) const { return linear * p + translation; }
    Vec3 applyDirection(const Vec3& d) const { return linear * d; }
    Affine operator*(const Affine& o) const { return {linear * o.linear, linear * o.translation + translation}; }
    Affine inverse() const {
        const Mat3 inv = linear.inverse();
        return {inv, -(inv * translation)};
    }
    static Affine translationOnly(const Vec3& t) { return {Mat3::identity(), t}; }
};

struct Aabb {
    Vec3 lo{kInf, kInf, kInf};
    Vec3 hi{-kInf, -kInf, -kInf};

    bool valid() const { return lo.x <= hi.x && lo.y <= hi.y && lo.z <= hi.z; }
    void expand(const Vec3& p) {
        for (int i = 0; i < 3; ++i) {
            lo[i] = std::min(lo[i], p[i]);
            hi[i] = std::max(hi[i], p[i]);
        }
    }
    void merge(const Aabb& o) {
        if (!o.valid()) return;
        expand(o.lo);
        expand(o.hi);
    }
    Vec3 center() const { return (lo + hi) * 0.5; }
    Vec3 size() const { return hi - lo; }
    bool overlaps(const Aabb& o) const {
        for (int i = 0; i < 3; ++i)
            if (hi[i] < o.lo[i] || lo[i] > o.hi[i]) return false;
        return true;
    }
    Aabb intersection(const Aabb& o) const {
        Aabb r;
        for (int i = 0; i < 3; ++i) {
            r.lo[i] = std::max(lo[i], o.lo[i]);
            r.hi[i] = std::min(hi[i], o.hi[i]);
        }
        return r;
    }
};

}
