#pragma once
#include "trim.hpp"

namespace fly {
// Angular rate of the moving velocity frame plus the commanded change
// of incidence and slip within that frame. All vectors in body space.
inline V3 windTurn(const Flow &f, const WindAxes &w, V3 acceleration, double rollRate,
                   double alphaRate, double betaRate) {
    V3 flightTurn = cross(w.along, acceleration) / std::max(8., f.speed);
    return flightTurn + w.along * rollRate + east * alphaRate + w.normal * betaRate;
}

inline constexpr double rateTime = .052;

inline double rollAuthority(double speed, double separation) {
    return rad(54. + 48. * ramp(65., 132., speed)) * (1 - .5 * separation);
}

// Recovery moves the same sprung stick as a manual roll. Rate feedback
// anticipates the bank accumulated while the aircraft rolls to a stop.
inline Pilot recoveryInput(Pilot p, const Flow &f, const WindAxes &w, V3 up, double separation,
                           V3 rates, double rho) {
    if (p.level) {
        double bank = std::atan2(-dot(up, w.side), dot(up, w.normal));
        double horizon = norm2(cross(w.along, up));
        // Cancelling the rate lag leaves s(s + w)^2 + k w^2.
        // Its first two roots coincide at k = 4w/27, w = stick frequency.
        constexpr double gain = 4. * Controls::stickFrequency / 27.;
        double required = gain * (bank + rateTime * dot(rates, w.along));
        double correction = std::clamp(required / rollAuthority(f.speed, separation), -1., 1.);
        p.roll -= correction * ramp(.01, .28, horizon) * (1. - std::abs(p.roll));

        // Convert the desired change in normal load back to stick travel,
        // retaining the low-speed unload and full pilot override.
        double vertical = dot(w.along, up);
        double horizontal = std::sqrt(horizon);
        double bankCos = dot(w.normal, up) / std::max(.08, horizontal);
        double load = ramp(4.5, 10.5, pressureFactor(rho) * f.section * f.section);
        double neutral = horizontal * bankFactor(bankCos) * load;
        double delta = -std::clamp(vertical * f.speed * .55 / gravity, -1.7, 1.7) * bankCos * load;
        double travel = delta / (delta > 0. ? 5.5 - neutral : neutral + 3.);
        p.pitch += std::clamp(travel, -1., 1.) * (1. - std::abs(p.pitch));
    }
    return p;
}

inline V3 rateCommand(const Flow &f, const WindAxes &w, V3 up, const Pilot &pilot, const Trim &set,
                      double rho, double separation) {
    double k = pressureFactor(rho);
    double lift = k * f.section * f.section * wing(f.alpha, separation).lift;
    double side = -.68 * k * f.speed * f.body.x;
    V3 a = w.normal * lift + east * side + north * set.thrust - up * gravity;
    double alphaRate = std::clamp(8.5 * (set.alpha - f.alpha), -.72, .72);
    double betaRate = std::clamp(6.5 * (-rad(7.) * pilot.yaw - f.beta), -.68, .68);
    double vertical = dot(up, w.along);
    V3 horizon = cross(w.along, up);
    // Parallel transport alone changes bank during a climbing turn.
    // Fade out world-relative heading compensation at either pole.
    double h2 = norm2(horizon);
    double headingRate = dot(horizon, a) / (std::max(f.speed, 8.) * std::max(.03, h2));
    double response = rollAuthority(f.speed, separation);
    if (pilot.agile && !pilot.level) {
        response *= 1. + .115 * ramp(.12, .86, std::abs(pilot.roll));
    }
    double rollRate = pilot.roll * response - vertical * headingRate * ramp(.03, .24, h2);
    V3 target = windTurn(f, w, a, rollRate, alphaRate, betaRate);
    // Diminished authority near a stall. Keep some ability to point
    // downhill in slow flight. This is a fly-by-wire game controller.
    double authority = .45 + .55 * ramp(28., 63., f.speed);
    double maxRate = 4.4 * authority;
    double scale = std::min(authority, maxRate / std::max(.01, length(target)));
    return target * scale;
}
} // namespace fly
