#pragma once
#include "approach_track.hpp"
#include "traveler_gear.hpp"

namespace fly::traveler {
// The head is carried in the body's right, forward, up frame. Seat only
// drives the base eye. User look and zoom belong on the returned view.
struct Seat {
    // Adjacent is a nearby sample of the same take, deltaSeconds signed.
    void takeover(const ApproachView &current, const ApproachView &adjacent, double deltaSeconds);
    void reset(const Flight &flight);

    // Advance once after Flight and Gear, with the same step in seconds.
    void step(const Flight &flight, const Gear &gear, double dt = 1. / 240.);
    ApproachView view(const Flight &flight, double compensation) const;

  private:
    Spring<V3> shoulder, deflection; // m
    Spring<V3> gaze;                 // pitch, bank, heading in rad
    Spring<V3> scan;                 // seconds across image width, height
    V3 previousRates{}, residual{}, fixation{}, vibration{};
    double elapsed{}, nextFixation{}, nextVibration{}, breath{};
    unsigned seed{};
    std::array<double, 3> wheels{};
    double fov{}, nearPlane{}, offsetX{}, offsetY{};

    void start(V3 rates, double phase);
};
} // namespace fly::traveler
