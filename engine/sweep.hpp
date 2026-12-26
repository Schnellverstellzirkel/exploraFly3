#pragma once
#include "space.hpp"

namespace fly::wyvern {
#define SWEEP_CONSTANT(name, value) inline constexpr double name = value;
#include "sweep.inc"
#undef SWEEP_CONSTANT

// Right-hand angles about +Z. Apply control deflection before sweep.
// Each rotating pivot cap and the outboard aileron remain rigid.
inline double sweptAngle(V3 point, double boost, int part = 0) {
    double x = std::abs(point.x);
    if (boost <= 0. || point.y <= sweepCutoff || (part != 19 && x <= sweepStart)) {
        return 0.;
    }
    double t = (part == 19 || part == 10 || part == 11)
                   ? 1.
                   : std::min((x - sweepStart) / (sweepEnd - sweepStart), 1.);
    return -std::copysign(rad(sweepDegrees) * std::min(boost, 1.) * t * t * (3. - 2. * t), point.x);
}

inline V3 sweepArm(V3 p) {
    return {p.x - std::copysign(sweepPivotX, p.x), p.y - sweepPivotY, 0.};
}

inline V3 rotatedWing(V3 p, double angle) {
    if (angle == 0.) {
        return p;
    }
    V3 q = sweepArm(p);
    return p + q * (std::cos(angle) - 1.) + V3{-q.y, q.x, 0.} * std::sin(angle);
}

inline V3 sweptPoint(V3 point, double boost, int part = 0) {
    return rotatedWing(point, sweptAngle(point, boost, part));
}
} // namespace fly::wyvern
