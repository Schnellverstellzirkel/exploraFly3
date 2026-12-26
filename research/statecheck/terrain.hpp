#pragma once
#include "patches.hpp"

namespace statecheck {
// Vertical height of the actual unmorphed, finest SW-to-NE triangle
// tessellation, using the same four source samples as Terrain::elevation.
inline double meshHeight(const fly::Terrain &field, double x, double y) {
    constexpr int n = fly::patchCells / fly::patchSide;
    static_assert(n * fly::patchSide == fly::patchCells);
    double u = (x - field.origin.x) / fly::gridStep, v = (y - field.origin.y) / fly::gridStep;
    if (!(u >= 0 && v >= 0 && u < field.width - 1 && v < field.height - 1)) {
        return -112.;
    }
    int i = int(u), j = int(v);
    const auto *a = field.values.data() + j * field.width + i;
    u -= i;
    v -= j;
    int cross = a[0] + a[field.width + 1] - a[1] - a[field.width];
    double s = n * u - int(n * u), t = n * v - int(n * v);
    double mixed = u * v + (std::min(s, t) - s * t) / (n * n);
    return fly::altitude(a[0]) +
           ((a[1] - a[0]) * u + (a[field.width] - a[0]) * v + cross * mixed) / 16.;
}
} // namespace statecheck
