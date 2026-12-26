#pragma once
#include "wing.hpp"

namespace fly {
// One actuator disk for the coaxial pair. Both available shaft power
// and residual jet thrust lapse with density in this approximation.
struct Python {
    static constexpr double area = pi * wyvern::propRadius * wyvern::propRadius;
    static constexpr double shaft = .84 * 3670 * 745.6998715822702;
    static constexpr double jet = 1180 * 4.4482216152605;
    static constexpr double work = shaft / (2 * 1.225 * area);
    static constexpr double reduction = 6.5;

    double speed, scale;

    Python(double airspeed, double rho)
        : speed(std::max(0., airspeed)), scale(2 * rho * area / Wyvern::mass) {}

    // Solve u(v+u)^2 = power/(2 rho A) for the induced velocity u.
    // The static and high-speed asymptotes are both upper bounds.
    double induced(double power) const {
        double p = work * saturate(power);
        if (p <= 0.) {
            return 0.;
        }
        double v = speed;
        if (v * v * v > 16 * p) {
            double u = p / (v * v);
            for (int i = 0; i < 3; i++) {
                double d = v + u;
                u -= (u * d * d - p) / (d * (v + 3 * u));
            }
            return u;
        }
        // Keep the relative error bounded near rest and near idle.
        double s = std::cbrt(p);
        double u = p / (v * v + s * (s + .68 * v));
        for (int i = 0; i < 5; i++) {
            double d = v + u;
            u -= (u * d * d - p) / (d * (v + 3 * u));
        }
        return u;
    }

    // Acceleration along the aircraft's nose in m/s².
    double output(double power) const {
        double u = induced(power);
        return scale * (u * (speed + u) + saturate(power) * work * (jet / shaft));
    }

    // Invert the sum of disk and jet thrust. This lets trim work in
    // acceleration units while the engine integrates fractional power.
    double throttle(double desired) const {
        if (desired <= 0 || scale <= 0) {
            return 0.;
        }
        double v = speed, t = desired / scale;
        if (t >= work * (1 / std::max(v, 1.) + jet / shaft)) {
            return 1.;
        }
        double u = 2 * t / (v + std::sqrt(v * v + 4 * t));
        for (int i = 0; i < 4; i++) {
            double d = v + u, factor = 1 + d * (jet / shaft);
            u -= (u * d * factor - t) / ((d + u) * factor + u * d * (jet / shaft));
        }
        return saturate(u * (v + u) * (v + u) / work);
    }

    // S.4 constant-speed unit. The lever's last few percent select takeoff.
    static constexpr double rpm(double power) {
        return (7800. + 200. * ramp(.94, 1., power)) / reduction;
    }
};
} // namespace fly
