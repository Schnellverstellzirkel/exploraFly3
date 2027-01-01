#pragma once
#include "approach_track.hpp"
#include "sound.hpp"
#include "terrain_sound.hpp"
#include "traveler_disk.hpp"
#include "traveler_wing.hpp"
#include "wing.hpp"

namespace fly::traveler {
// Use the same signed distances for listening and wheel loads. Positive
// separation means airborne. A bridge can be the supporting surface.
struct Clearance {
    double centre;
    std::array<double, 3> wheels;
};

inline Clearance clearance(const Body &b, const auto &surface) {
    auto above = [&](Point p) { return p.z - surface(p.x, p.y); };
    Clearance c{above(b.centre), {}};
    for (unsigned j = 0; j < tyres.size(); ++j) {
        c.wheels[j] = above(b.at(tyres[j]));
    }
    return c;
}

inline SoundState soundOf(const ApproachView &frame, double elevation, const auto &surface) {
    const auto body = frame.body();
    const auto &listener = frame.camera;
    const auto &axes = body.axes;
    const auto gap = clearance(body, surface);
    const V3 air = axes.local(frame.velocity);
    double altitude = elevation + body.centre.z;
    double density = airDensity(altitude);
    double omega = frame.radiansPerSecond;
    auto disk = diskLoad(omega, air.y, density);
    SoundState s;
    s.speed = float(length(air));
    s.rpm = float(omega * (30. / pi));
    s.power = float(std::max(0., disk.torque * omega / ratedPower));
    s.induced = float(disk.induced);
    s.density = float(density);
    s.soundSpeed = float(speedOfSound(altitude));
    s.phase = float(std::remainder(frame.phase / (2 * pi), 2.));
    s.alpha = float(std::atan2(-air.z, std::max(.01, air.y)));
    s.slip = float(std::atan2(air.x, std::max(.01, air.y)));
    s.roll = float(frame.rates.y);
    s.load = 1.f;
    s.cockpit = 1.f;
    s.wingPan = float(dot(axes.right, listener.axes.right));
    double lateral = dot(listener.eye - body.centre, axes.right);
    s.portWall = float(.5 * Traveler::width + lateral);
    s.starboardWall = float(.5 * Traveler::width - lateral);
    auto emitter = [&](V3 p) {
        V3 delta = body.at(p) - listener.eye;
        double distance = length(delta);
        return SoundSource{float(distance),
                           float(dot(delta, listener.axes.right) / std::max(.5, distance))};
    };
    auto hub = emitter({0., ahead, 0.});
    s.range = hub.range;
    s.pan = hub.pan;
    s.axial =
        float(dot(listener.eye - body.at({0., ahead, 0.}), axes.forward)) / std::max(.5f, s.range);
    // The pair of auxiliary paths carries induction below the hub and
    // the single exhaust outlet under the right side of the cowling.
    s.port = emitter({0., ahead - .31, -.32});
    s.starboard = emitter({.19, ahead - .98, -.59});
    s.clearance = float(gap.centre);
    // At the airfield the local support can be a raised road deck.
    // Use the very same height that supports the wheels.
    acoustics::ImageSource prop(body.at({0., ahead, 0.}), listener.eye, listener.axes.right,
                                frame.velocity, s.soundSpeed);
    s.echoes[0] = prop.reflection(body.centre - zenith * gap.centre, zenith, .82);
    s.groundSpeed = float(std::hypot(frame.velocity.x, frame.velocity.y));
    for (unsigned j = 0; j < tyres.size(); ++j) {
        s.compression[j] = float(std::clamp(-gap.wheels[j], 0., .09));
    }
    return s;
}

inline void applyLoads(SoundState &sound, const auto &state, bool recovering) {
    // At handoff the measured disk and wheel estimates give way to the
    // integrated shaft, separation and suspension without resetting audio.
    sound.power = float(state.flight.power);
    sound.induced = float(state.flight.induced);
    sound.separation = float(state.flight.separation);
    sound.load = float(state.flight.load);
    for (unsigned i = 0; i < sound.compression.size(); ++i) {
        sound.compression[i] = float(state.gear.compression[i]);
    }
    if (recovering) {
        sound.volume = 0;
    }
}

inline SoundState listen(const ApproachView &view, const auto &site, uint32_t segment, bool glasses) {
    auto s = soundOf(view, site.elevation, [&](double x, double y) { return site.surface(x, y); });
    s.segment = segment;
    s.glasses = glasses;
    return s;
}
} // namespace fly::traveler
