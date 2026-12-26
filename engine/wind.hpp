#pragma once
#include "spectrum.hpp"
#include "terrain.hpp"

namespace fly {
// Air velocity in world metres per second. A query depends only on the
// given point and simulation time, including on replay and respawn.
struct Wind {
    double strength = 1.;                            // 0 disables the entire field
    double turbulence = 1.;                          // 0 retains the mean flow
    water::Breeze breeze{};                          // setting speed to 0 allows still-air thermals
    V3 sun = orientation(rad(238), rad(25)).forward; // unit direction toward the sun

    V3 direction() const { return unit({breeze.direction.x, breeze.direction.y, 0}); }

    // Independent of the flight strength control, shared with the cloud layer.
    V3 aloft() const { return direction() * (1.5 * breeze.speed); }

    V3 sample(const Terrain &field, Point position, double seconds) const;
};
} // namespace fly
