#pragma once
#include "branches_private.hpp"

namespace fly::branches::detail {
// Local millimetres. Axial +Z, transverse X and Y. A shoot can be projected
// into the material atlas or measured directly with the scan cross-sections.
struct Needles {
    double length, diameter, budsPerMM, pitch;
    bool paired;

    double stemRadius() const { return paired ? 1.95 : 1.04; }

    template <class Emit> void strands(double reach, Random rnd, Emit emit) const {
        double stem = stemRadius();
        double phase = 2. * pi * rnd();
        double inclination = pitch + .058 * rnd.signedUnit();
        double span = length * (1. + .119 * rnd.signedUnit());
        double frequency = budsPerMM * (1. + .137 * rnd.signedUnit());
        int count = std::max(1, int(frequency * reach + .5));
        for (int i = 0; i < count; ++i) {
            double t = (i + .5 + .39 * rnd.signedUnit()) / count;
            phase += 2.399963229728653 + .18 * rnd.signedUnit();
            V3 radial{std::cos(phase), std::sin(phase)};
            V3 u = zenith * (reach * t) + radial * (stem * (.66 - .13 * t));
            double base = inclination + .186 * rnd.signedUnit();
            double reachBud = span * (1. + .149 * rnd.signedUnit());
            double slope = rnd.signedUnit();
            for (int j = 0; j <= int(paired); ++j) {
                double hand = j == 0 ? -1. : 1.;
                double cosine = std::clamp(base + (paired ? .078 * hand * slope : 0.), .18, .978);
                V3 normal = unit(radial + cross(zenith, radial) * ((paired ? .113 * hand : 0.) +
                                                                   .058 * rnd.signedUnit()));
                V3 dir = zenith * cosine + normal * std::sqrt(1. - cosine * cosine);
                double l = reachBud * (1. + .055 * rnd.signedUnit());
                V3 v = u + l * dir;
                V3 elbow = u + .52 * l * dir +
                           l * (.026 * rnd.signedUnit() * cross(zenith, normal) + .036 * normal);
                double radius = .5 * diameter * (1. + .133 * rnd.signedUnit());
                double pigment = (.89 + .21 * t) * (1. + .191 * rnd.signedUnit());
                emit(u, elbow, v, normal, radius, pigment);
            }
        }
    }

    template <class Emit> void grow(double reach, Random rnd, Emit emit) const {
        double stem = stemRadius();
        emit(V3{}, zenith * reach, stem, .58 * stem, 0.);
        strands(reach, rnd, [&](V3 u, V3 elbow, V3 v, V3, double radius, double pigment) {
            emit(u, elbow, radius, radius * .98, pigment);
            emit(elbow, v, radius * .98, radius * .32, pigment);
        });
    }
};

inline constexpr Needles spruceNeedles{11.76, .989, 1.917, .579, false};
inline constexpr Needles pineNeedles{51.12, 1.32, .642, .696, true};
} // namespace fly::branches::detail
