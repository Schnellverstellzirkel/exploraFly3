#pragma once
#include "wing.hpp"

namespace fly {
// First-order relaxation toward a linearly moving target. h = dt / tau.
// Solve the filter analytically, including the target's motion during dt.
inline double relax(double state, double first, double last, double h) {
    double gain = -std::expm1(-h);
    double slope = h < 1e-4 ? h * (.5 - h * (1. / 6 - h / 24)) : 1 - gain / h;
    return state + gain * (first - state) + slope * (last - first);
}

inline double separationStep(double state, double a0, double a1, double speed, double dt) {
    double h = dt * std::max(speed, 5.) * Wyvern::span / (4.24 * Wyvern::area);
    return saturate(relax(state, separationAt(a0), separationAt(a1), h));
}
} // namespace fly
