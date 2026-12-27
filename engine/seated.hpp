#pragma once
#include "pilot_pose.hpp"
#include "head.hpp"

namespace fly::seated {
// Smooth transition from unit gain to the travel stop. Independent
// control and joint limits leave no hidden command beyond a stop.
inline double limit(double x, double peak, double radius) {
    double u = std::clamp(std::abs(x) - (peak - radius), 0., 2. * radius);
    double a = std::min(std::abs(x), peak + radius) - u * u / (4. * radius);
    return std::copysign(a, x);
}

inline double positive(double x, double radius) {
    double t = std::clamp(x + radius, 0., 2. * radius);
    return std::max(0., x - radius) + t * t / (4. * radius);
}

inline PilotPose solve(const HeadMotion &h, V3 carry = {}, V3 motion = {}, V3 seatTurn = {}) {
    PilotPose p;
    const double t = std::clamp(h.twist.value, -HeadMotion::twistStop, HeadMotion::twistStop);
    double across = t / HeadMotion::twistStop;
    // The upper thoracic spine follows the chin. A harness keeps the
    // rear shoulder near the seat, so the opposite shoulder advances
    // as the clavicles turn and the sternum comes forward.
    double clavicle = .71 * t;
    V3 lean = h.shoulder.value + carry;
    double forward = .176 * positive(std::abs(std::sin(clavicle)) - .042, .042);
    double duck = std::max(0., -std::sin(h.tilt.value));
    p.trunk = attitude(clavicle, -rad(8.) * duck * duck - rad(4.) * across * across,
                       -.086 * across + .32 * lean.x);
    V3 move{.75 * lean.x - .018 * across, forward + .80 * lean.y, .70 * lean.z};
    p.trunkShift = PilotPose::shoulders + move - p.trunk * PilotPose::shoulders;

    // Split rotation between the lower neck and the occipital joint.
    // The lower lateral bend translates the head even when the upper
    // joint counter-bends and the apparent roll is nearly zero.
    double yaw = limit(h.pan.value - motion.z - t, rad(78.), rad(9.));
    double effort = yaw / rad(78.);
    double reach = effort * effort;
    double elevation = h.tilt.value + motion.x;
    double pitch =
        limit(elevation, rad(elevation < 0 ? 65. - 33. * reach : 73. - 25. * reach), rad(9.));
    double bank = limit(motion.y, rad(27. - 6. * reach), rad(5.));
    p.head = spin(seatTurn) * attitude(t + yaw, pitch, bank);
    Rotation lower = attitude(t + .25 * yaw, .40 * pitch - rad(5.) * reach, .24 * yaw + .27 * bank);
    V3 base = p.onChest(PilotPose::neck) + V3{.25 * lean.x, .20 * lean.y, .3 * lean.z};
    V3 joint = base + lower * (PilotPose::skull - PilotPose::neck);
    // Keep an oriented cranial envelope forward of the head pad.
    V3 back = p.head.inverse() * north;
    // Oriented bounds for the jaw and the hair. Max of two support
    // functions gives the support of their convex hull in pad space.
    V3 jaw{.105 * back.x, .127 * back.y, .121 * back.z};
    V3 crown{.133 * back.x, .142 * back.y, .14 * back.z};
    double reachBack = std::max(length(jaw) - dot(V3{0., .008, -.015}, back),
                                length(crown) - dot(V3{0., .015, .078}, back));
    double rear = joint.y - reachBack;
    joint.y += positive(-.384 - rear, .008);
    p.headShift = joint - p.head * PilotPose::skull;
    p.eyePan = rad(12.) * HeadMotion::soft(h.pan.rate / rad(120.)) +
               limit(h.pan.value - t - yaw, rad(12.), rad(4.));
    p.eyeTilt = rad(9.) * HeadMotion::soft(h.tilt.rate / rad(105.)) +
                limit(h.tilt.value - pitch, rad(13.), rad(3.));
    return p;
}
} // namespace fly::seated
