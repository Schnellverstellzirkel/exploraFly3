#pragma once
#include "mount.hpp"
#include "rotation.hpp"

namespace fly::eyewear {
// Effective rectilinear focal length for the delivered 1280 by 720 clip.
// The original glasses can capture a wider view. Keep this horizontal
// field through resizing and preserve square pixels. See research/video.
constexpr double horizontal = rad(62.72660442790012);

inline double field(double aspect) {
    return 2. * std::atan(std::tan(horizontal * .5) / aspect);
}

// Keep the camera calibration above for the measurement and replay rigs.
// The pilot starts at the wide stop of the variable focal length lens.
constexpr double wide = rad(124), narrow = rad(1);

inline double focalRatio(double vertical, double aspect) {
    return std::tan(.5 * vertical) * aspect;
}

inline double setZoom(double ratio, double steps, double aspect) {
    double lo = std::log(std::tan(.5 * narrow)), hi = std::log(std::tan(.5 * wide));
    double target = std::clamp(std::log(ratio) - .14 * steps, lo, hi);
    return 2. * std::atan(std::exp(target) / aspect);
}

inline double lookGain(double ratio) {
    // Hold centre screen speed per input count below the calibrated FOV.
    return std::min(1., ratio / std::tan(.5 * horizontal));
}

// Match the delivered horizontal field at the wide stop without altering
// the stored zoom. Keep the 1 degree inspection stop in either profile.
inline double captureField(double vertical, double aspect) {
    double low = std::tan(.5 * narrow), high = std::tan(.5 * wide);
    double x = std::clamp((focalRatio(vertical, aspect) - low) / (high - low), 0., 1.);
    return 2. * std::atan(std::lerp(low, std::tan(.5 * horizontal), x) / aspect);
}

// Residual motion after gyro stabilization. Use simulation time and the
// actual rotating shaft so pause, a seek and the same pose all agree.
// Attenuate angular vibration in a narrow field to keep inspection usable.
inline void motion(Camera &camera, const AirView &craft, double time, unsigned mountId) {
    if (!craft.visible) {
        return;
    }
    double near = 1. / (1. + craft.clearance / 55.);
    double buffet = std::min(1.5, std::abs(craft.load - 1.) * .3 + .24 * near + .7 * craft.boost);
    double sway = mountId == 0 ? 1. : (mountId < 4 ? .70 : .33);
    double strength = sway * std::min(1., std::tan(.5 * camera.verticalFov) * 4.);
    double t = time * 2. * pi;
    double power = std::clamp(craft.power, 0., 1.);
    double harmonic = .000095 * power * std::sin(craft.frontAngle);
    double slow = t * .33 + .35 * std::sin(.18 * t);
    double wing = .00016 + buffet * .00048;
    V3 residual{.0015 * std::sin(slow) + wing * std::cos(2.93 * t + .5 * std::sin(.69 * t)) +
                    harmonic,
                .0013 * std::sin(.58 * t + .6) + wing * std::sin(4.62 * t + .2 * slow),
                .0011 * std::sin(.81 * slow + .45) +
                    wing * std::sin(3.71 * t + .7 * std::cos(.83 * t)) - .5 * harmonic};
    auto rotation = spin(camera.axes.world(residual * strength));
    auto &b = camera.axes;
    b = {rotation * b.right, rotation * b.forward, rotation * b.up};
}

// Estimate relative to the midpoint of the two eyes, in the pilot's head.
// Camera in the left corner of the spectacles, just inside the helmet visor.
// Pan and tilt rotate the lens around the head, not its entrance pupil.
constexpr V3 corner{-.069, .021, .019};
constexpr V3 pivot{0., -.070, 0.};

inline Camera view(const AirView &craft, double vertical, double pan = 0., double tilt = 0.) {
    constexpr auto base = mount(Mount::cockpit);
    // Below the chin, keep the lens clear of the harness while the viewing
    // direction continues its full sweep. The limit has unit slope at entry.
    double t = std::min(0., tilt + rad(32.));
    double travel = tilt - t + t / (1. - t / rad(8.));
    const auto head = orientation(pan, travel);
    const auto aim = orientation(pan, base.pitch + tilt);
    const auto body = craft.axes;
    const auto origin = base.position + pivot + head.world(corner - pivot);
    const double ty = std::tan(vertical * .5), tx = std::tan(rad(62.));
    const double nearPlane = .029 / std::sqrt(1. + ty * ty + tx * tx);
    return {craft.centre + body.world(origin),
            {body.world(aim.right), body.world(aim.forward), body.world(aim.up)},
            vertical,
            nearPlane};
}
} // namespace fly::eyewear
