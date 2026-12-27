#pragma once
#include "loft.hpp"

namespace fly::wyvern {
// Glazed sliding hood forward of this hoop, metal fairing aft.
inline constexpr double aftBow = -.70;

inline constexpr double hoodLip(double y) {
    return 1.222 - .050 * y;
}

// Vertex of the convex mirror and the sight line from its centre.
inline constexpr V3 mirrorCentre{-.046, .319, 1.635};
inline constexpr V3 mirrorAim{-.315, -1, -.084};
inline constexpr double mirrorRadius = .310;

inline V3 mirrorNormal() {
    return unit(unit(eye - mirrorCentre) + unit(mirrorAim));
}

void framing(Builder &b);
void armourGlass(Builder &b);
void hoodGlass(Builder &b);
void quarterGlass(Builder &b, double pillar);
} // namespace fly::wyvern
