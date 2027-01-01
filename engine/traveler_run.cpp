#include "traveler_run.hpp"

namespace fly::traveler {

double Airfield::margin(Point p) const {
    double x = p.x - west, y = p.y - south;
    return std::min({x, y, width - x, width - y});
}

void AircraftState::advance(const Pilot &pilot, Airfield site, double dt) {
    gear.step(flight, pilot, site.ground, dt);
    if (!gear.crashed) {
        seat.step(flight, gear, dt);
    }
}

void Run::take(const ApproachTrack &track, double at, Airfield site) {
    *this = {};
    start = at;
    auto sample = track.sample(at);
    home = sample.body().centre;
    state.flight.takeover(sample, site.elevation);
    state.gear.takeover(state.flight, site.ground);

    // The final sample is held until the loop wraps. Use the incoming
    // tangent there and preserve the sampled shaft at the current time.
    constexpr double last = double(ApproachTrack::samples - 1) / ApproachTrack::hz;
    double dt = at + Timeline::step <= last ? Timeline::step : -Timeline::step;
    state.seat.takeover(sample, track.sample(std::min(last, at) + dt), dt);
}

void Run::flaps() {
    auto &setting = state.flight.flapTarget;
    setting = setting >= .5 ? 0. : 1.;
}

void Run::returnToAir(Airfield site) {
    Point p = state.flight.centre;
    if (site.margin(p) < 256.) {
        // Clear the boundary guard even after an oblique crossing.
        p.x = std::clamp(p.x, site.west + 300., site.west + site.width - 300.);
        p.y = std::clamp(p.y, site.south + 300., site.south + site.width - 300.);
    }
    V3 forward = state.flight.body().axes.forward;
    V3 direction = state.flight.velocity;
    direction.z = 0.;
    if (norm2(direction) < 16.) {
        direction = {forward.x, forward.y, 0.};
    }
    // Keep the intended course unless it points out of the surveyed world.
    // Inspect roughly fourteen seconds of level flight at the reset speed.
    direction = unit(direction, north);
    if (site.margin(p + direction * 720.) < 256.) {
        V3 inbound = home - p;
        direction = unit({inbound.x, inbound.y, 0.}, north);
    }
    double high = site.ground(p.x, p.y);
    for (int i = 1; i <= 36; ++i) {
        auto q = p + direction * (20. * i);
        high = std::max(high, site.ground(q.x, q.y));
    }
    p.z = high + 210.;
    state.flight.reset(p, std::atan2(direction.x, direction.y), site.elevation);
    state.gear.reset();
    state.seat.reset(state.flight);
    command = {};
    recovery = 0;
}

bool Run::step(const Pilot &pilot, Airfield site) {
    if (recovery) {
        if (--recovery) {
            return false;
        }
    } else {
        command = pilot;
        state.advance(command, site, Timeline::step);
        if (state.gear.crashed) {
            recovery = Timeline::hz / 2;
            return false;
        }
        if (site.margin(state.flight.centre) >= 256.) {
            return false;
        }
    }
    returnToAir(site);
    return true;
}

AircraftState Run::preview(Airfield site) const {
    // Predict only the unfinished part of this tick on a disposable copy.
    // No collision, control, phase or suspension state feeds back into the
    // next fixed tick. Even a predicted crash waits for confirmation.
    auto sample = state;
    if (clock.lead() > 0. && !recovery) {
        sample.advance(command, site, clock.lead());
    }
    return sample;
}
} // namespace fly::traveler
