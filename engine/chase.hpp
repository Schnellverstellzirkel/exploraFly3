#pragma once
#include "rotation.hpp"

namespace fly::chase {
// Radians about the aircraft's forward direction. Keeping the correction
// in the aircraft frame makes it independent of heading and world position.
inline double wrap(double x) {
    return std::abs(x) > pi ? std::remainder(x, 2 * pi) : x;
}

inline double smooth(double x) {
    x = std::clamp(x, 0., 1.);
    return x * x * (3. - 2. * x);
}

inline double desired(double bank) {
    // At inversion the aircraft can roll through the upright camera.
    // The sine envelope joins continuously across the signed pi boundary.
    const double lean = rad(27.) * std::sin(bank) * smooth((std::abs(bank) - rad(24.)) / rad(64.));
    return lean - bank;
}

inline float initial(const Axes &body) {
    if (std::hypot(body.right.z, body.up.z) < 1.e-7) {
        return 0.f;
    }
    return float(desired(std::atan2(-body.right.z, body.up.z)));
}

inline float advance(float offset, Rotation before, Rotation after, double dt) {
    if (dt <= 0.) {
        return offset;
    }
    // Remove just the twist from the actual step. The residual is the
    // minimal rotation carrying the old forward vector onto the new one.
    const Rotation change = before.inverse() * after;
    const double twist = 2. * std::atan2(change.v.y, change.w);
    const double carried = wrap(offset - twist);
    const V3 up = after.inverse() * zenith;
    const double horizontal = std::hypot(up.x, up.z);
    if (horizontal < .06) {
        return float(carried);
    }
    const double confidence = smooth((horizontal - .06) / .34);
    const double target = desired(std::atan2(-up.x, up.z));
    double error = wrap(target - carried);
    // Pick one direction at the ambiguous half-turn of a vertical loop.
    if (std::abs(error) > pi - 1.e-5) {
        error = std::abs(error);
    }
    const double gain = -std::expm1(-9. * dt * confidence);
    const double limit = rad(105.) * dt;
    const double changeRoll = gain * error;
    return float(
        wrap(carried + changeRoll / std::sqrt(1. + changeRoll * changeRoll / (limit * limit))));
}

inline Axes level(const Axes &body, double offset) {
    double c = std::cos(offset), s = std::sin(offset);
    return {body.right * c - body.up * s, body.forward, body.up * c + body.right * s};
}

inline Axes look(const Axes &body, float offset, V3 rates, double pan, double tilt) {
    Axes basis = level(body, offset);
    // A short inertial lag about pitch and yaw. Track translation exactly
    // even in boost. Free look is applied after the lag.
    V3 lag = body.world({-.085 * rates.x, 0., -.085 * rates.z});
    auto trail = spin(lag / std::sqrt(1. + norm2(lag) / (rad(5.) * rad(5.))));
    Axes local = orientation(pan, tilt - rad(11.5));
    return {trail * basis.world(local.right), trail * basis.world(local.forward),
            trail * basis.world(local.up)};
}

// Protect the lower wingtip at the ordinary chase lens. Manual zoom can
// still crop it. Ease into the larger boom distance over the last metre.
inline double distance(double nominal, double offset) {
    const double span = smooth((std::abs(std::sin(offset)) - .55) / .45);
    return nominal * (1. + .39 * span);
}
} // namespace fly::chase
