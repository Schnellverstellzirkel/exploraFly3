#pragma once
#include "traveler_body.hpp"

namespace fly::traveler {
struct DiskLoad {
    double thrust, torque, induced;
};

// Fixed-pitch, two-bladed disk. Work in units of S = V + omega R.
// V / S covers both a stationary aircraft and a stopped propeller
// without tabulating unbounded advance ratios or dividing by rpm.
inline DiskLoad diskLoad(double omega, double airspeed, double density) {
    struct Knot {
        float flow, torque, dFlow, dTorque;
    };

    static constexpr Knot disk[] = {
#include "traveler_disk.inc"
    };
    constexpr int n = std::size(disk) - 1;
    const double r = shaft::radius;
    const double v = std::max(0., airspeed);
    double scale = v + r * std::max(0., omega);
    if (scale <= 0.) {
        return {};
    }
    double index = n * v / scale;
    unsigned i = std::min(unsigned(index), unsigned(n - 1));
    const auto &a = disk[i];
    const auto &b = disk[i + 1];
    double t = index - i;
    double h = t * t * (3. - 2. * t), l = t * (1. - t) * (1. - t), u = t * t * (t - 1.);
    auto fit = [&](double x, double y, double dx, double dy) {
        return x + h * (y - x) + l * dx + u * dy;
    };
    double induced = scale * fit(a.flow, b.flow, a.dFlow, b.dFlow);
    double q = fit(a.torque, b.torque, a.dTorque, b.dTorque);
    double areaMass = density * pi * r * r;
    return {2 * areaMass * induced * (v + induced), areaMass * r * scale * scale * q, induced};
}

constexpr double ratedPower = 150. * 745.6998715822702;
constexpr double ratedRpm = 2700.;
constexpr double ratedTorque = ratedPower / (ratedRpm * (pi / 30.));
} // namespace fly::traveler
