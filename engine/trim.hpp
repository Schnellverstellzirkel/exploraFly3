#pragma once
#include "forces.hpp"
#include "controls.hpp"
#include "propulsion.hpp"

namespace fly {
// Wind axes expressed in the aircraft's frame. All are defined even
// at zero speed. side x along == normal.
struct WindAxes {
    V3 side, along, normal;

    explicit WindAxes(const Flow &f) {
        normal = {0, std::sin(f.alpha), std::cos(f.alpha)};
        along = unit(f.body);
        side = cross(along, normal);
    }
};

// 1/cos(bank), with a continuous first derivative through knife-edge.
// Inverted steady flight requests negative wing lift.
inline double bankFactor(double z) {
    constexpr double transition = .42;
    if (std::abs(z) >= transition) {
        return 1. / z;
    }
    double x = z / transition;
    return x * (2. - x * x) / transition;
}

struct Trim {
    double alpha{}, thrust{}, normal{}; // rad, m/s² along nose, desired normal g
    static constexpr double cruiseSpeed = 125, surgeSpeed = 383 * .44704;
};

// Correct lift for the normal component of thrust. A stick held against
// the stop can pull through the attached limit at low equivalent speed.
inline double incidence(const Trim &t, double q, double pitch) {
    double margin = rad(5.5) * pitch * pitch * (1. - ramp(9., 25., q));
    double slope = q * Wyvern::liftSlope;
    double error =
        t.normal * gravity - slope * (t.alpha - Wyvern::zero) - t.thrust * std::sin(t.alpha);
    double divisor = std::max(.01, slope + t.thrust * std::cos(t.alpha));
    return std::clamp(t.alpha + error / divisor, Wyvern::zero - Wyvern::inverted - margin,
                      Wyvern::zero + Wyvern::onset + margin);
}

inline Trim trim(const Flow &f, const WindAxes &wind, V3 worldUp, const Pilot &input, double rho,
                 double verticalError = 0.) {
    double vertical = std::clamp(dot(wind.along, worldUp), -1., 1.);
    double horizontal = std::sqrt(std::max(0., 1. - vertical * vertical));
    double bankCos = dot(wind.normal, worldUp) / std::max(.08, horizontal);
    double q = pressureFactor(rho) * f.section * f.section;
    double neutral = horizontal * bankFactor(bankCos);
    double stick = input.pitch;
    if (!input.level && !input.cruise && input.boost == 0) {
        // Ease into best glide as the energy bleeds off. The zero-drag
        // intercept and induced term are equal at maximum L/D.
        double cl = std::sqrt(Wyvern::parasitic / Wyvern::induced);
        // Descending into denser air requires a gradual reduction in
        // true airspeed. Include dV/dt ≈ V² sin(γ) / (2 H) with H ≈ 10 km.
        double load = std::max(1., std::abs(bankFactor(bankCos)));
        double gradient =
            -2 * Wyvern::parasitic * load / (cl * (1 + f.speed * f.speed / (2 * gravity * 10000.)));
        double cosine = 1 / std::sqrt(1 + gradient * gradient);
        double sink =
            std::clamp(gradient * cosine + (q * cl / (gravity * load) - cosine) * .21, -.27, 0.);
        neutral += std::clamp((sink - vertical) * f.speed * .44 / gravity, -1.5, 1.5) *
                   bankFactor(bankCos) * (1. - std::abs(stick));
    } else {
        neutral += std::clamp(verticalError * .85 / gravity, -.32, .32) * bankFactor(bankCos);
    }
    // Unload as lift runs out, so neutral stick recovers from a stall.
    neutral *= ramp(4.5, 10.5, q);
    Trim t;
    // At full deflection the pilot commands the same signed load
    // through knife-edge and inverted flight as when upright.
    t.normal = std::clamp(std::lerp(neutral, stick > 0. ? 5.5 : -3., std::abs(stick)), -3., 5.5);
    if (input.agile && !input.level) {
        // Keep the precision zone around centred controls. Give an intentional
        // pull more authority, bounded by the same attached-flow limits.
        t.normal += (stick > 0. ? .62 : -.36) * ramp(.18, 1., std::abs(stick));
    }
    t.alpha = incidence(t, q, stick);
    if (!input.cruise && input.boost == 0) {
        return t;
    }
    double available = Python(f.speed, rho).output(1.);
    for (int pass = 0; pass < 5; pass++) {
        double drag = q * wing(t.alpha, separationAt(t.alpha), input.brake).drag;
        double thrust = drag + gravity * vertical + (Trim::cruiseSpeed - f.speed) * .48;
        double cruise = input.cruise ? std::clamp(thrust / std::cos(t.alpha), 0., available) : 0.;
        t.thrust = std::lerp(cruise, available, input.boost) * (1 - input.brake);
        double previous = t.alpha;
        t.alpha = incidence(t, q, stick);
        if (std::abs(t.alpha - previous) < 1.e-10) {
            break;
        }
    }
    return t;
}
} // namespace fly
