#pragma once
#include "flight.hpp"
#include "terrain.hpp"

namespace fly {
struct Impact {
    double fraction = 2.; // 0..1 on contact, including existing overlap
    Point point{};
    V3 normal = zenith;

    explicit operator bool() const { return fraction <= 1.; }
};

// State is unchanged. The caller can respawn, or interpolate to the hit.
Impact sweepTerrain(const Terrain &field, const Airframe &before, const Airframe &after);

// Keep XY and at least the requested altitude. Bearing is in radians.
Point safeLaunch(const Terrain &field, Point requested, double bearing);
} // namespace fly
