#pragma once
#include "rhythm.hpp"
#include "seated.hpp"
#include <cstdint>

namespace fly::wearable {
inline double sample(uint32_t n, uint32_t stream) {
    uint32_t x = n * 0x9e3779b9u + stream * 0x85ebca6bu;
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    return (x ^ (x >> 16)) * (2. / 4294967296.) - 1.;
}

// A cubic B-spline low-pass and its derivative (a broad band-pass).
// Overlapping support avoids coming to rest at every knot. Evaluating at
// absolute simulation time works on cuts, fractional ticks and seeks.
struct Noise {
    double value, slope;

    Noise(double t, uint32_t stream) {
        double base = std::floor(t), u = t - base, v = 1. - u;
        auto i = uint32_t(int64_t(base));
        const double a = sample(i - 1, stream), b = sample(i, stream);
        const double c = sample(i + 1, stream), d = sample(i + 2, stream);
        value = (a * v * v * v + b * (4. - 6. * u * u + 3. * u * u * u) +
                 c * (4. - 6. * v * v + 3. * v * v * v) + d * u * u * u) / 6.;
        slope = .5 * v * v * (b - a) + (.5 + u * v) * (c - b) + .5 * u * u * (d - c);
    }
};

// The chest rises and moves forward. Inhalation is a little shorter
// than exhalation. Vary timing and depth without restarting the cycle.
inline double breath(double time) {
    double cycle = .28 * time + .105 * Noise(.16 * time, 9).value;
    double phase = cycle - std::floor(cycle);
    double expansion = phase < .39 ? phase / .39 : (1. - phase) / .61;
    return (2. * ramp(0., 1., expansion) - 1.) * (1. + .38 * Noise(.31 * time, 10).value);
}

// Force to displacement for a damped seat/head mode, evaluated in closed
// form at blade-pass frequency. No 8P signal sampled into a 240 Hz spring.
inline V3 propeller(const Airframe &a) {
    if (a.rpm <= 0.) {
        return {};
    }
    double speed = std::clamp(a.rpm / 1200., 0., 1.4);
    double drive = speed * speed * (.28 + .72 * saturate(a.power));
    auto harmonic = [&](double order) {
        double r = (order * a.rpm / 60.) / 5.2;
        double x = 1. - r * r, y = 2. * .46 * r;
        double p = order * a.rotorPhase, s = std::sin(p), c = std::cos(p);
        return V3{x * s - y * c, x * c + y * s, .4 * (x * s - y * c)} *
               (.026 * drive / (x * x + y * y));
    };
    return harmonic(4.) + .42 * harmonic(8.);
}

// A brief upper-neck lead on a small correction. The shoulders retain
// their full lag. The lead tends to a fixed angle on a fast crossing look.
inline HeadMotion glance(HeadMotion h) {
    double speed2 = h.pan.rate * h.pan.rate + h.tilt.rate * h.tilt.rate;
    double lead = .022 / std::sqrt(1. + speed2 / (rad(85.) * rad(85.)));
    h.pan.value += lead * h.pan.rate;
    h.tilt.value += lead * h.tilt.rate;
    return h;
}

// Peak response of the derivative band is near one quarter of its knot
// rate. Separate lateral sway and heave from the faster head response.
struct Excitation {
    V3 travel, rotation;

    Excitation(double time, double seat, double shake, double buffet) {
        double sway = Noise(3.98 * time, 4).slope;
        double lift = Noise(4.34 * time, 5).slope;
        double pitch = Noise(21.3 * time, 6).slope;
        double roll = Noise(18.9 * time, 7).slope;
        travel = V3{.0113 * sway, -.0015 * lift, .0069 * lift} * seat +
                 V3{.00038 * roll, -.00024 * pitch, .00086 * pitch} * buffet;
        rotation = V3{.00135 * lift, .0018 * sway, -.00082 * sway} * seat +
                   V3{.0026 * pitch, .00135 * roll, -.00155 * roll} * shake;
    }
};

struct Reading {
    PilotPose pilot;
    V3 correction;
};

inline Reading read(const Airframe &a, const HeadMotion &rider, const RigStabilizer &stable,
                    double time, double zoom, double rake) {
    const auto h = glance(rider);
    const V3 axis = attitude(h.pan.value, h.tilt.value + rake) * north;
    // A downward forward look brings the instrument panel into near focus.
    // In that posture the pilot braces relative to the cabin. The horizon
    // remains free to move through a bank.
    double inverseRange = -axis.z / (wyvern::eye.z - wyvern::chartCentre.z);
    double near = ramp(1. / 1.45, 1. / .56, inverseRange) * ramp(.33, .71, axis.y);
    double load = HeadMotion::soft((a.load - 1.) * .57);
    double ease = (1. - .44 * load * load) * zoom;

    // Residual postural sway and thoracic movement share one physical
    // origin with the pilot's reflection. Express travel in aircraft axes.
    double inhale = breath(time);
    double scan = Noise(.83 * time, 1).value, lean = Noise(.74 * time, 2).value;
    double nod = Noise(.96 * time, 3).value;
    V3 carry = V3{.008 * lean, .0031 * inhale, .0023 * inhale - .002 * nod} * ease;
    V3 turn = V3{rad(.91 * nod - .15 * inhale), rad(.74 * lean), rad(2.36 * scan)} *
              (ease * (1. - .48 * near));

    // Unresolved seat excitation. Dynamic pressure gates the background.
    // Separation, manoeuvre loads and exploration boost add broadband buffet.
    double q = airDensity(a.location.z) * a.speed * a.speed / (1.225 * 125. * 125.);
    double flow = std::sqrt(q / (.76 + q));
    double incidence = a.alpha - Wyvern::zero;
    double stall = std::abs(incidence) / (incidence < 0. ? Wyvern::inverted : Wyvern::onset);
    double buffet = flow * saturate(.64 * ramp(1.9, 4.8, std::abs(a.load)) +
                                    .48 * ramp(.77, 1.04, stall) + .82 * a.separation +
                                    .36 * ramp(1.65, 3.2, q) + .26 * a.boost);
    double seat = flow * (1. - .60 * near) * ease;
    double shake = (flow * (1. - .86 * near) + 1.2 * buffet) * zoom;
    auto excite = [&](double t) { return Excitation(t, seat, shake, buffet * zoom); };
    const auto motion = excite(time);
    const V3 shaft = propeller(a) * zoom;

    // Counter-rotate about the skull to hold a nearby instrument against
    // torso displacement. Include the forward lever to the spectacles
    // in the range. At infinity translation calls for no correction.
    constexpr double lever = (wyvern::eye + wyvern::spectacleCamera - PilotPose::skull).y;
    V3 fix = cross(motion.travel, axis) * (near / (.75 + lever));

    // Relative bending of the upper neck as the harness moves the chest.
    // From small-angle kinematics, a delay d over a lever L gives v*d/L.
    // The limit keeps an abrupt stop from pulling the lens through the pad.
    V3 lag = cross(h.shoulder.rate, zenith) * (.026 / .13);
    lag *= ease / std::sqrt(1. + norm2(lag) / (rad(1.35) * rad(1.35)));
    V3 head = stable.headTurn() * (1. - .74 * near) + lag + fix + motion.rotation + shaft;
    auto pilot = seated::solve(h, carry + motion.travel, h.turn.value * zoom + turn, head);

    // Electronic correction is rotation about the entrance pupil. Share
    // the crop budget between body and head. A short causal binomial
    // filter smooths involuntary angular movement. Sample the excitation at
    // the current load, keeping steering and changes of load immediate.
    constexpr double dt = .025;
    V3 smooth = (motion.rotation + 4. * excite(time - dt).rotation +
                 6. * excite(time - 2. * dt).rotation + 4. * excite(time - 3. * dt).rotation +
                 excite(time - 4. * dt).rotation) / 16.;
    V3 correction = stable.memory().angle + smooth - motion.rotation - .90 * shaft;
    constexpr double limit = RigStabilizer::limit;
    return {pilot, correction / std::sqrt(1. + norm2(correction) / (limit * limit))};
}
} // namespace fly::wearable
