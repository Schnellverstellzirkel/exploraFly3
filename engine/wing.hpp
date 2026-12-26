#pragma once
#include "wyvern.hpp"

namespace fly {
constexpr double gravity = 9.80665;
constexpr double knot = 1852. / 3600.;

constexpr double saturate(double x) {
    return std::clamp(x, 0., 1.);
}

constexpr double ramp(double a, double b, double x) {
    double t = saturate((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}

// Clean S.4. SI units. The zero-lift incidence is the chord-weighted
// integral of the actual wing loft. See tests/foil.cpp and research/wyvern.
struct Wyvern {
    static constexpr double mass = 21200 * .45359237;
    static constexpr double span = wyvern::span, area = wyvern::area;
    static constexpr double aspect = span * span / area;
    static constexpr double efficiency = .825;
    static constexpr double induced = 1 / (pi * efficiency * aspect);
    static constexpr double parasitic = .02938501;
    static constexpr double liftSlope = 2 * pi / (1 + 2 / (aspect * efficiency));
    static constexpr double zero = rad(-3.586886943);
    static constexpr double onset = rad(16.81), inverted = rad(13.5);
};

inline double airDensity(double height) {
    // Lapse rate to the tropopause then an isothermal continuation.
    if (height <= 11000) {
        return 1.225 * std::pow(1 - 2.25577e-5 * std::max(-500., height), 4.25588);
    }
    return .3639 * std::exp(-(height - 11000) / 6342.);
}

inline double speedOfSound(double height) {
    // Same lapse and isothermal continuation used by the aerodynamic model.
    const double temperature = 288.15 - .0065 * std::clamp(height, -500., 11000.);
    return std::sqrt(1.4 * 287.05 * temperature);
}

struct Polar {
    double lift{}, drag{};
};

inline double separationAt(double alpha) {
    double effective = alpha - Wyvern::zero;
    double start = effective > 0 ? Wyvern::onset : Wyvern::inverted;
    return ramp(start, start + rad(10.), std::abs(effective));
}

inline Polar wing(double alpha, double separation, double brake = 0.) {
    // Incidence and camber shift the attached curve. Once fully separated
    // use the actual flow direction so reverse flow remains continuous.
    double s = std::sin(alpha), c = std::cos(alpha);
    double detached = .94 * 2 * s * c;
    double effective = alpha - Wyvern::zero;
    double attached = Wyvern::liftSlope * std::clamp(effective, -rad(16.5), rad(19.5));
    double blend = std::max(saturate(separation), ramp(rad(19.5), rad(35.), std::abs(effective)));
    double cl = std::lerp(attached, detached, blend);
    double cd = Wyvern::parasitic + Wyvern::induced * cl * cl +
                blend * (1.84 * s * s + .052 * (1 - c)) + .060 * saturate(brake);
    return {cl, cd};
}
} // namespace fly
