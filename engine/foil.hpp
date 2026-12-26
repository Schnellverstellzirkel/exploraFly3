#pragma once
#include "loft.hpp"

namespace fly::wyvern {
// Closed trailing edge, thickness expressed as a fraction of chord.
inline double halfThickness(double t, double thickness) {
    return 5 * thickness *
           (.2969 * std::sqrt(t) + t * (-.126 + t * (-.3516 + t * (.2843 - .1036 * t))));
}

struct Profile {
    double fraction, height;

    Profile(double u, double thickness, double camber, double incidence) {
        double s = 1. - 2. * u;
        double t = fraction = s * s * (1.59 - .59 * s * s);
        height = std::copysign(halfThickness(t, thickness), s) + 4 * camber * t * (1 - t) +
                 (.3 - t) * std::tan(incidence);
    }
};

struct Section {
    double leading, trailing, level, thickness, camber, incidence;

    double chord() const { return leading - trailing; }

    V3 point(double x, double u) const {
        Profile p(u, thickness, camber, incidence);
        return {x, leading - chord() * p.fraction, level + chord() * p.height};
    }
};

Section wingSection(double x);
} // namespace fly::wyvern
