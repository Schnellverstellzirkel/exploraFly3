#pragma once
#include "controls.hpp"
#include "rotation.hpp"
#include "traveler_body.hpp"

namespace fly {
struct ApproachView;

namespace traveler {
// Free flight only. The site owns ground contact and the eye in the cabin.
struct Flight {
    Point centre{};
    Rotation orientation{};
    V3 velocity{}, rates{}, acceleration{}; // world m/s, body rad/s, world m/s²
    double phase{}, radiansPerSecond{}, load{1.}; // rad, rad/s, positive body-up g
    double power{}, induced{}, separation{}; // power / 150 hp, axial m/s, detached fraction
    F4 aim{}; // yoke right and aft, retained throttle, actual flaps

    double flapTarget{}; // 0..1, electric actuator
    double trim{};       // -1..1 nose-down/up bias relative to the starting trim

    Body body() const { return {centre, orientation.axes()}; }

    // Elevation is the site's MSL offset in metres. Heading is east of north.
    void takeover(const ApproachView &view, double elevation);
    void reset(Point origin, double heading, double elevation, double speed = 115. * .44704,
               double massKg = 800.);

    // One fixed tick. Positive yaw is right pedal. A signed boost moves
    // the throttle. Braking also closes it. A released lever holds position.
    void step(const Pilot &input, double dt = 1. / 240.);

  private:
    friend struct Gear;
    Spring<V3> stick;
    double site{}, mass{800.}, throttle{}, flaps{};
    V3 balance{}; // pitch, roll, yaw moment coefficients at trim
    std::array<double, 2> wake{};

    struct Change;
    V3 inertia() const;
    void flareTrim(double clearance);
    void setTrim(double alpha);
    Change forces(V3 command) const;
    void integrate(const Flight &sample, const Change &change, double dt);
};
} // namespace traveler
} // namespace fly
