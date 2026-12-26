#pragma once
#include "separation.hpp"

namespace fly {
// In the body frame x points out the right wing, y through the nose.
// The component along the span does not contribute to section lift.
struct Flow {
    V3 body;
    double speed, section, alpha, beta;

    explicit Flow(V3 v)
        : body(v), speed(length(v)), section(std::sqrt(v.y * v.y + v.z * v.z)),
          alpha(section > 1e-8 ? std::atan2(-v.z, v.y) : 0.), beta(std::atan2(v.x, section)) {}
};

struct ForceStep {
    V3 body;
    double load; // wing lift in g
    double drag; // resistance in m/s²
};

constexpr double pressureFactor(double rho) {
    return (.5 * Wyvern::area / Wyvern::mass) * rho;
}

// Frozen midpoint coefficients. Rotate in the section plane, analytically
// decay sideslip, and apply quadratic drag. No lift work, even at large dt.
inline ForceStep deflect(const Flow &f, Polar p, double rho, double dt, double side = .68) {
    double k = pressureFactor(rho);
    double decay = k * f.speed * p.drag * dt;
    double middle = 1. / (1. + decay * .5);
    double angle = k * f.section * middle * p.lift * dt;
    double c = std::cos(angle), s = std::sin(angle);
    V3 v = f.body;
    double x = v.x * std::exp(-side * k * f.speed * middle * dt);
    V3 out = {x, v.y * c - v.z * s, v.z * c + v.y * s};
    return {out / (1. + decay), k * f.section * f.section * middle * middle * p.lift / gravity,
            k * f.speed * f.speed * middle * middle * p.drag};
}

struct Kinematics {
    Point location;
    V3 velocity;
};

// Split gravity and a frozen motor acceleration around the air-relative
// impulse. Position includes both half-ballistic drifts.
inline void translate(Kinematics &k, V3 changeInVelocity, V3 acceleration, double dt) {
    V3 delta = acceleration * dt + changeInVelocity;
    k.location += (k.velocity + delta * .5) * dt;
    k.velocity += delta;
}
} // namespace fly
