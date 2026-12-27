// Rotations of the camera, for paths and for flying.
#pragma once
#include <algorithm>
#include <cmath>

namespace rotation {

constexpr double kDegrees = 57.295779513082320877;

struct Vec {
    double x = 0, y = 0, z = 0;
    Vec operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec operator+(const Vec &o) const { return {x + o.x, y + o.y, z + o.z}; }
};

struct Quat {
    double w = 1, x = 0, y = 0, z = 0;
    Quat operator*(const Quat &o) const {
        return {w * o.w - x * o.x - y * o.y - z * o.z, w * o.x + x * o.w + y * o.z - z * o.y,
                w * o.y - x * o.z + y * o.w + z * o.x, w * o.z + x * o.y - y * o.x + z * o.w};
    }
    Quat Inverse() const { return {w, -x, -y, -z}; }
};

// A rotation given as axis times angle, and back. Log takes the shorter way round.
inline Quat Exp(const Vec &v) {
    double angle = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    double s = angle < 1e-9 ? 0.5 : std::sin(angle / 2) / angle;
    return {std::cos(angle / 2), v.x * s, v.y * s, v.z * s};
}
inline Vec Log(const Quat &q) {
    double sign = q.w < 0 ? -1 : 1, n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    double s = n < 1e-9 ? 2 * sign : 2 * sign * std::atan2(n, std::fabs(q.w)) / n;
    return Vec{q.x, q.y, q.z} * s;
}

inline Quat FromAngles(const double *a) {
    return Exp({0, 0, a[1] / kDegrees}) * Exp({0, a[0] / kDegrees, 0}) * Exp({a[2] / kDegrees, 0, 0});
}
inline void ToAngles(const Quat &q, double *a) {
    double sine = 2 * (q.w * q.y - q.x * q.z);
    if (std::fabs(sine) > 1 - 1e-13) { // straight down or up, yaw and roll turn around the same axis
        a[0] = std::copysign(90.0, sine);
        a[1] = std::remainder(2 * std::atan2(q.z, q.w) * kDegrees, 360);
        a[2] = 0;
        return;
    }
    a[0] = std::asin(std::max(-1.0, std::min(1.0, sine))) * kDegrees;
    a[1] = std::atan2(2 * (q.w * q.z + q.x * q.y), 1 - 2 * (q.y * q.y + q.z * q.z)) * kDegrees;
    a[2] = std::atan2(2 * (q.w * q.x + q.y * q.z), 1 - 2 * (q.x * q.x + q.y * q.y)) * kDegrees;
}

inline Vec Rotate(const Quat &q, const Vec &v) {
    const Quat r = q * Quat{0, v.x, v.y, v.z} * q.Inverse();
    return {r.x, r.y, r.z};
}

} // namespace rotation
