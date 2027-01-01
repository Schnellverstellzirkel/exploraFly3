#pragma once
#include "flight.hpp"
#include "terrain.hpp"

namespace fly {
struct ContactLakes;

struct ContactSurface {
    const ContactLakes *lakes{};
    bool detailed = true;
};

struct Impact {
    double fraction = 2.; // 0..1 on contact, including existing overlap
    Point point{};
    V3 normal = zenith;

    explicit operator bool() const { return fraction <= 1.; }
};

// State is unchanged. The caller can respawn, or interpolate to the hit.
Impact sweepTerrain(const Terrain &field, const Airframe &before, const Airframe &after,
                    ContactSurface surface = {});

double contactHeight(const Terrain &field, Point point, ContactSurface surface = {});

// Required upward shift of eye to clear the target-to-eye segment.
double cameraGroundLift(const Terrain &field, Point target, Point eye, double margin,
                        ContactSurface surface = {});

// An external boom can also retract or turn away from a nearby roof.
Point cameraGroundEye(const Terrain &field, Point target, Point eye, double margin,
                      ContactSurface surface = {});

struct Recovery {
    Point point;
    double yaw{}, slope{};
};

// Wings level, normal cruise speed. Both angles are in radians.
Recovery safeRecovery(const Terrain &field, const Airframe &prior, const Impact &impact,
                      ContactSurface surface = {});

// Keep XY and at least the requested altitude. Bearing is in radians.
Point safeLaunch(const Terrain &field, Point requested, double bearing,
                 ContactSurface surface = {});
} // namespace fly
