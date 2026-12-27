#pragma once
#include "space.hpp"
#include <array>

namespace fly::traveler {
namespace shaft {
using vec3 = V3;
#include "../shaders/traveler_shaft.inc"
} // namespace shaft

// The aperture solve is in the reference camera basis. The propeller
// constrains two angular degrees of freedom. Estimate the last, rotation
// about the shaft, from the wing direction on the runway.
inline Axes datum() {
    V3 f = unit(shaft::axis);
    V3 r = shaft::right;
    constexpr double roll = rad(4.55);
    r = unit(r * std::cos(roll) + cross(r, f) * std::sin(roll));
    V3 u = unit(cross(r, f));
    return {cross(f, u), f, u};
}

// Nominal fuselage stations in inches. A flight-model reference near
// the wing is more useful for estimating velocity than the moving eye.
constexpr double diskStation = 7.6, centreStation = 86.;
constexpr double inch = .0254;
constexpr double ahead = (centreStation - diskStation) * inch;
constexpr double halfTrack = 49.5 * inch;
constexpr double mainStation = 100.15, noseStation = 36.08;

// Extended contact points. Main and nose stations use the same origin
// as the body. Travel and tyre deflection are inferred along local up.
constexpr double mains = (centreStation - mainStation) * inch;
constexpr double nose = (centreStation - noseStation) * inch;
constexpr std::array<V3, 3> tyres{
    {{-halfTrack, mains, -1.12}, {halfTrack, mains, -1.12}, {0., nose, -1.16}}};

struct Body {
    Point centre;
    Axes axes;

    Point at(V3 v) const { return centre + axes.world(v); }

    static Body fromCabin(Point origin, const Axes &cabin) {
        auto d = datum();
        Axes b{cabin.world(d.right), cabin.world(d.forward), cabin.world(d.up)};
        return {origin + cabin.world(shaft::hub) - b.forward * ahead, b};
    }

    Axes reference() const {
        auto d = datum();
        return {axes.world(d.local(east)), axes.world(d.local(north)), axes.world(d.local(zenith))};
    }

    Point cabinOrigin() const {
        return centre + axes.forward * ahead - reference().world(shaft::hub);
    }
};
} // namespace fly::traveler
