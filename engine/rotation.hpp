#pragma once
#include "space.hpp"

namespace fly {
// Unit quaternion, active rotation from aircraft to world. Composition
// applies the right factor first. Angular velocities are in body axes.
struct Rotation {
    double w{1};
    V3 v{};

    constexpr Rotation inverse() const { return {w, -v}; }

    constexpr Rotation operator*(Rotation r) const {
        return {w * r.w - dot(v, r.v), r.v * w + v * r.w + cross(v, r.v)};
    }

    constexpr V3 operator*(V3 a) const {
        V3 b = 2 * cross(v, a);
        return a + b * w + cross(v, b);
    }

    constexpr Axes axes() const { return {*this * east, *this * north, *this * zenith}; }

    Rotation normalized() const {
        double n = w * w + norm2(v);
        double k = std::abs(n - 1.) < 1e-8 ? 1.5 - .5 * n : 1 / std::sqrt(n);
        return {w * k, v * k};
    }

    // Principal rotation vector, magnitude <= pi. Both quaternion signs
    // represent the same pose. Prefer the shortest arc when interpolating.
    V3 vector() const {
        double m = length(v);
        double k = m > 1e-9 ? 2 * std::atan2(m, std::abs(w)) / m : 2;
        return v * std::copysign(k, w);
    }
};

inline Rotation spin(V3 turn) {
    double a2 = norm2(turn);
    if (a2 < .01) {
        double c = 1 + a2 * (-1. / 8 + a2 * (1. / 384 + a2 * (-1. / 46080 + a2 / 10321920)));
        double s = .5 + a2 * (-1. / 48 + a2 * (1. / 3840 + a2 * (-1. / 645120 + a2 / 185794560)));
        return {c, turn * s};
    }
    double a = std::sqrt(a2);
    return {std::cos(.5 * a), turn * (std::sin(.5 * a) / a)};
}

inline Rotation attitude(double heading, double elevation = 0, double bank = 0) {
    return spin(zenith * (-heading)) * spin(east * elevation) * spin(north * bank);
}

inline Rotation interpolate(Rotation a, Rotation b, double t) {
    return (a * spin((a.inverse() * b).vector() * t)).normalized();
}

// Linearly varying angular rate, Magnus expansion in body convention.
// The order matters: a pitch then roll differs from a roll then pitch.
inline Rotation advance(Rotation q, V3 from, V3 to, double dt) {
    V3 angle = (from + to) * (.5 * dt) + cross(from, to) * (dt * dt / 12.);
    return (q * spin(angle)).normalized();
}
} // namespace fly
