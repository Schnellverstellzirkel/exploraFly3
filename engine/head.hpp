#pragma once
#include "flight.hpp"
#include "timeline.hpp"
#include "wyvern.hpp"

namespace fly {
// A point of regard is an input. Where a strapped pilot can put the
// spectacles depends on neck travel and how far the shoulders have caught up.
struct HeadMotion {
    Spring<double> pan{}, tilt{};
    Spring<V3> shoulder{}, turn{};
    double panAcceleration{}, tiltAcceleration{};
    Spring<double> twist{};

    // Command stops are wider than the anatomical range. The last few
    // degrees are absorbed by the compliant stop at the neck.
    static constexpr double panStop = rad(124.), lowStop = rad(-69.), highStop = rad(77.);
    static constexpr double twistStop = rad(42.);

    static constexpr double torso(double yaw) {
        double f = std::clamp(yaw / panStop, -1., 1.);
        return twistStop * f * (.21 + .79 * f * f);
    }

    explicit constexpr HeadMotion(double yaw = 0., double pitch = 0.)
        : pan{yaw}, tilt{pitch}, twist{torso(yaw)} {}

    static double soft(double x) { return x / std::sqrt(1. + x * x); }

    // Minimum integral of squared jerk to arrive at rest at a moving
    // target. Replanning uses position, velocity AND acceleration at the
    // current tick. Evaluate only the short prefix in normalized time.
    static void reach(Spring<double> &joint, double &accel, double error, double squaredReach,
                      double dt, bool pursuit) {
        // Limit the change in planning horizon for very large opposing
        // commands. The restoring drive still grows with the error.
        double reach2 = pursuit ? squaredReach / (1. + .09 * squaredReach) : squaredReach;
        double d = deg(std::sqrt(reach2));
        // At rest j(0) = 60*error/t^3. Making t^3 affine in angular
        // reach keeps the initial drive increasing all the way to the
        // stop. A steeper law steers *away* from a sweeping target when
        // alternating updates straddle the current look direction.
        // A camera on the skull has a finite response even to a single
        // mouse count. The faster control law remains the naked-eye
        // steering mode and the decoder for earlier recordings.
        double t = pursuit ? std::cbrt(.14 * .14 * .14 + .000532 * d)
                           : std::cbrt(.022 * .022 * .022 + .00026 * d);
        // Foreshorten the next reach as kinetic energy builds. Keep
        // full braking authority for a reversal.
        if (error * joint.rate > 0.) {
            double w = joint.rate / (pursuit ? rad(206.) : rad(243.));
            double w2 = w * w;
            error /= std::sqrt(1. + w2 * w2 * w2);
        }
        double s = joint.rate * t, k = accel * t * t;
        double b = 10. * error - 6. * s - 1.5 * k;
        double c = -15. * error + 8. * s + 1.5 * k;
        double e = 6. * error - 3. * s - .5 * k;
        double u = std::min(dt / t, 1.);
        joint.value += u * (s + u * (.5 * k + u * (b + u * (c + u * e))));
        joint.rate = (s + u * (k + u * (3. * b + u * (4. * c + u * 5. * e)))) / t;
        accel = (k + u * (6. * b + u * (12. * c + u * 20. * e))) / (t * t);
    }

    void aim(double yaw, double pitch, double dt, bool seated = true, bool pursuit = false) {
        if (dt <= 0.) {
            return;
        }
        double dx = seated ? std::clamp(yaw, -panStop, panStop) - pan.value
                           : std::remainder(yaw - pan.value, 2. * pi);
        double dy = (seated ? std::clamp(pitch, lowStop, highStop) : pitch) - tilt.value;
        // Predict excursion even when the target has just stopped. A
        // change of mind can still brake the reach immediately.
        const double coast = pursuit ? .19 : .030;
        double x = dx * dx + coast * coast * pan.rate * pan.rate;
        double y = dy * dy + coast * coast * tilt.rate * tilt.rate;
        // Release that coupling as one axis arrives. Otherwise a wide
        // pan keeps the pitch horizon long even after a small nod.
        double product = x * y;
        double azimuth = x + (pursuit ? .30 : .55) * product / (x + .18 * y + 1e-18);
        double elevation = y + .18 * product / (y + .18 * x + 1e-18);
        if (pursuit && seated) {
            // A crossing glance recruits the fast yaw first. Extend
            // the nod while both axes are doing work. Sharing *kinetic*
            // excursion keeps the drive odd in the target error even
            // under alternating commands. Pure scans are unaffected.
            double vx = coast * pan.rate, vy = coast * tilt.rate;
            double swing = vx * vx / (1. + vx * vx / (rad(38.) * rad(38.)));
            double nod = vy * vy / (vy * vy + .03 * vx * vx + rad(.75) * rad(.75));
            elevation += 150. * swing * nod;
        }
        reach(pan, panAcceleration, dx, azimuth, dt, pursuit);
        reach(tilt, tiltAcceleration, dy, elevation, dt, pursuit);
        if (!seated) {
            pan.value = std::remainder(pan.value, 2. * pi);
        }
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

    // Smooth aerodynamic buffet intensity [0, 1] driven by high-G loading (|G| > 2.2),
    // high dynamic pressure / boost, and near-stall or separated flow. Stateless in
    // Airframe so flight-trace checkpoints and reverse seeks stay bit-for-bit exact.
    static double buffetDrive(const Airframe &s) {
        if (s.speed <= 15.) {
            return 0.;
        }
        double rho = airDensity(s.location.z);
        double q = (rho * s.speed * s.speed) / (1.225 * 125. * 125.);
        double qScale = q / (.35 + q);
        double highG = ramp(2.2, 5.2, std::abs(s.load));
        double highQ = .45 * ramp(1.65, 3.2, q) + .35 * saturate(s.boost);
        double effective = s.alpha - Wyvern::zero;
        double onset = effective >= 0. ? Wyvern::onset : Wyvern::inverted;
        double margin = std::abs(effective) / onset;
        double preStall = .55 * ramp(.74, 1.02, margin) + .85 * saturate(s.separation);
        return qScale * saturate(highG + preStall + highQ);
    }

    // Airframe structural micro-vibration (4P/8P contra-rotating propeller orders +
    // tiny slipstream shimmer) plus 14–26 Hz organic high-G / pre-stall buffet shake.
    // All rotor harmonics use integer multiples of rotorPhase so 2*pi wraps are C^inf.
    static V3 airframeTremor(const Airframe &s) {
        if (s.rpm <= 0. && s.speed <= 15.) {
            return {};
        }
        V3 tremor{};
        if (s.rpm > 0.) {
            double rpmFrac = std::clamp(s.rpm / 1200., 0., 1.4);
            double engineLoad = .35 + .65 * saturate(s.power) + .25 * saturate(s.boost);
            double propAmp = rpmFrac * rpmFrac * engineLoad;
            double p4 = 4. * s.rotorPhase;
            double p8 = 8. * s.rotorPhase;
            tremor += {propAmp * (.00022 * std::sin(p4) + .00011 * std::sin(p8 + .42)),
                       propAmp * (.00018 * std::cos(p4 + .31) - .00010 * std::sin(p8 + 1.15)),
                       propAmp * (.00014 * std::sin(p4 + 1.24) + .00007 * std::cos(p8 + .67))};
        }
        if (s.speed > 15.) {
            double rho = airDensity(s.location.z);
            double q = (rho * s.speed * s.speed) / (1.225 * 125. * 125.);
            double slipAmp = .000085 * (q / (.6 + q));
            double s1 =
                2. * s.rotorPhase + .21 * s.location.x + .16 * s.location.y - .14 * s.location.z;
            double s2 =
                2. * s.rotorPhase - .18 * s.location.x + .23 * s.location.y + .11 * s.location.z;
            double s3 =
                2. * s.rotorPhase + .12 * s.location.x - .22 * s.location.y + .19 * s.location.z;
            tremor += {slipAmp * std::sin(s1), slipAmp * .82 * std::cos(s2),
                       slipAmp * .65 * std::sin(s3 + .7)};
            double buffet = buffetDrive(s);
            if (buffet > 0.) {
                // Organic dual-sine oscillation locked to 14–26 Hz across all headings
                // (1P ~20 Hz shifted ±5 Hz by two orthogonal 3D frozen-turbulence vectors).
                double b1 =
                    s.rotorPhase + .24 * s.location.x + .17 * s.location.y + .13 * s.location.z;
                double b2 =
                    s.rotorPhase - .19 * s.location.x + .25 * s.location.y - .16 * s.location.z;
                double swell = .72 + .28 * std::sin(.055 * s.location.x - .041 * s.location.y +
                                                    .063 * s.location.z);
                double amp = buffet * swell;
                double pitchWave = .58 * std::sin(b1) + .42 * std::sin(b2 + 1.13);
                double rollWave = .54 * std::cos(b1 + .62) - .46 * std::sin(b2 + .29);
                double yawWave = .52 * std::sin(b2 + 1.94) + .48 * std::cos(b1 + 2.31);
                tremor += {amp * .0042 * pitchWave, amp * .0034 * rollWave, amp * .0024 * yawWave};
            }
        }
        return tremor;
    }

    static V3 buffetHeave(const Airframe &s) {
        double buffet = buffetDrive(s);
        if (buffet <= 0.) {
            return {};
        }
        double b1 = s.rotorPhase + .24 * s.location.x + .17 * s.location.y + .13 * s.location.z;
        double b2 = s.rotorPhase - .19 * s.location.x + .25 * s.location.y - .16 * s.location.z;
        double swell =
            .72 + .28 * std::sin(.055 * s.location.x - .041 * s.location.y + .063 * s.location.z);
        double amp = buffet * swell;
        return {amp * .0016 * std::cos(b2 + .47), amp * .0009 * std::sin(b1 + 1.71),
                amp * .0022 * (.60 * std::sin(b1 + .33) + .40 * std::cos(b2 + .89))};
    }

    void advance(const Airframe &before, const Airframe &after, double yaw, double pitch,
                 bool cockpit, double dt = Timeline::step, bool pursuit = false) {
        if (dt <= 0.) {
            return;
        }
        aim(yaw, pitch, dt, cockpit, pursuit);
        if (!cockpit) {
            return;
        }
        V3 f = support(before, after, dt);
        double side = soft(-f.x * 1.6), surge = soft(-f.y * 1.3);
        double drop = soft((f.z - 1.) * .62);
        double sweep = soft(pan.rate / rad(155.));
        double nod = soft(tilt.rate / rad(116.));
        double down = std::max(0., -std::sin(tilt.value));
        double leftRight = std::sin(pan.value);
        double brace = 1. - .32 * std::abs(drop);
        // The chin leads. The shoulder girdle turns further for a
        // sustained check, with a delayed release on the way home.
        twist.approach(torso(pan.value), 18. * brace, dt);
        double across = twist.value / twistStop;
        V3 follow{.033 * leftRight + .009 * sweep - .079 * across,
                  .072 * down * down + .019 * leftRight * leftRight,
                  -.030 * down - .018 * sweep * sweep + .010 * nod};
        V3 slip{.022 * side, .020 * surge, -.028 * drop};
        V3 heaveBefore = buffetHeave(before), heaveAfter = buffetHeave(after);
        shoulder.value -= heaveBefore;
        shoulder.approach(follow * brace + slip, 17., dt);
        shoulder.value += heaveAfter;

        V3 up = after.pose.inverse() * zenith;
        V3 right{std::cos(pan.value), -leftRight, 0.};
        double horizon = dot(up, right);
        double tiltBack = soft(after.rates.y * .72);
        double lookIn = soft(-after.rates.z * 3. + after.rates.y * .25);
        // A level scan recruits the shoulders with only a small dip
        // of the chin. In a nod the upper neck trails the lower neck.
        double tuck = pursuit ? .66 : 7.7;
        double followPitch = pursuit ? -2.4 : 2.;
        double cant = pursuit ? 3.6 : 8.2;
        V3 rotation{rad(-1.9 * drop - tuck * sweep * sweep - 1.25 * surge + followPitch * nod),
                    rad(11.5 * horizon - 3.5 * tiltBack + 2.5 * leftRight + cant * sweep +
                        2.8 * side - 9.5 * across),
                    rad(-3.9 * lookIn - 1.25 * side)};
        // Step the low-frequency neck spring cleanly without high-frequency
        // vibration polluting turn.rate, then restore instantaneous airframe tremor.
        V3 vibBefore = airframeTremor(before), vibAfter = airframeTremor(after);
        turn.value -= vibBefore;
        turn.approach(rotation * brace, 26., dt);
        turn.value += vibAfter;
    }
};
} // namespace fly
