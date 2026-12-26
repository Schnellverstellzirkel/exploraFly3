#pragma once
#include "flight.hpp"
#include "timeline.hpp"
#include "wyvern.hpp"

namespace fly {
// The mouse sets a point of regard. It never directly rotates the spectacles.
// Pan/tilt are the voluntary part of the look. The second pair of springs
// represents the movement of the neck base (m) and the residual turn (rad).
struct HeadMotion {
    Spring<double> pan{}, tilt{};
    Spring<V3> shoulder{}, turn{};

    explicit constexpr HeadMotion(double yaw = 0., double pitch = 0.) : pan{yaw}, tilt{pitch} {}

    static double soft(double x) { return x / std::sqrt(1. + x * x); }

    void aim(double yaw, double pitch, double dt) {
        double dx = std::remainder(yaw - pan.value, 2. * pi);
        double dy = pitch - tilt.value;
        // A common bandwidth preserves diagonal direction. Include the
        // deceleration distance so bandwidth doesn't spike when passing
        // through a target at speed. See research/rhythm/GLANCES.md.
        constexpr double coast = .18;
        double reach = std::sqrt(dx * dx + dy * dy +
                                 coast * coast * (pan.rate * pan.rate + tilt.rate * tilt.rate));
        double omega = 3. + 1. / (.012 + .007 * deg(reach));
        pan.approach(pan.value + dx, omega, dt);
        pan.value = std::remainder(pan.value, 2. * pi);
        tilt.approach(pitch, omega, dt);
    }

    // Specific force at the seat, in g, including rotation around the centre
    // of mass. Free fall gives zero. Normal straight flight gives about +1Z.
    static V3 support(const Airframe &a, const Airframe &b, double dt) {
        const auto inverse = b.pose.inverse();
        V3 linear = inverse * ((b.velocity - a.velocity) / dt + zenith * gravity);
        V3 w = (a.rates + b.rates) * .5;
        V3 angular = cross((b.rates - a.rates) / dt, wyvern::eye) + cross(w, cross(w, wyvern::eye));
        return (linear + angular) / gravity;
    }

    void advance(const Airframe &before, const Airframe &after, double yaw, double pitch,
                 bool cockpit, double dt = Timeline::step) {
        if (dt <= 0.) {
            return;
        }
        aim(yaw, pitch, dt);
        // An external observer can pan, but is not in the seat.
        if (!cockpit) {
            return;
        }

        V3 f = support(before, after, dt);
        // Bound each component separately. The exploration drive can
        // otherwise suppress the lateral response or push through the pad.
        double side = soft(-f.x * 1.6), surge = soft(-f.y * 1.3);
        double drop = soft((f.z - 1.) * .62);
        double sweep = soft(pan.rate / rad(98.));
        double nod = soft(tilt.rate / rad(75.));
        double down = std::max(0., -std::sin(tilt.value));
        double leftRight = std::sin(pan.value);
        double aft = .5 * (1. - std::cos(pan.value));
        double brace = 1. - .32 * std::abs(drop);
        // The torso follows the chin with a delay. Lean around the seat
        // to look behind, or forward to inspect instruments. This motion
        // has parallax even when electronic correction steadies the horizon.
        V3 follow{.038 * leftRight + .016 * sweep, .053 * down * down + .030 * aft,
                  -.018 * down - .013 * sweep * sweep + .009 * nod};
        V3 slip{.022 * side, .020 * surge, -.028 * drop};
        shoulder.approach(follow * brace + slip, 14., dt);

        // Roll partially toward earth-up in the current sightline. At
        // inverted or vertical attitudes this projection has no pole.
        V3 up = after.pose.inverse() * zenith;
        V3 right{std::cos(pan.value), -leftRight, 0.};
        double horizon = dot(up, right);
        double tiltBack = soft(after.rates.y * .72);
        double lookIn = soft(-after.rates.z * 3. + after.rates.y * .25);
        V3 rotation{
            rad(-1.9 * drop - 2.6 * sweep * sweep - 1.25 * surge + 1.45 * nod),
            rad(11.5 * horizon - 3.5 * tiltBack + 3.7 * leftRight + 5.9 * sweep + 2.8 * side),
            rad(-3.9 * lookIn - 1.25 * side)};
        turn.approach(rotation * brace, 21., dt);
    }
};
} // namespace fly
