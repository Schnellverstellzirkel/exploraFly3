#pragma once
#include "mount.hpp"
#include "rotation.hpp"
#include "wearable.hpp"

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

// Estimate relative to the midpoint of the two eyes, in the pilot's head.
// Camera in the left corner of the spectacles.
// Pan and tilt rotate the lens around the head, not its entrance pupil.
constexpr V3 corner = wyvern::spectacleCamera;
constexpr V3 pivot{0., -.070, 0.};

// Smooth a non-repeating succession of head positions. This is a function
// of simulation time so seeking or sampling at a different FPS is harmless.
inline double drift(double phase, uint32_t stream) {
    double whole = std::floor(phase), u = phase - whole;
    auto index = uint32_t(int64_t(whole));
    return std::lerp(wearable::sample(index, stream), wearable::sample(index + 1, stream),
                     u * u * u * (10. + u * (6. * u - 15.)));
}

// The same physical reading drives the visible pilot and the lens.
// Hold still during extreme telephoto inspection. Voluntary yaw and
// shoulder travel are independent of zoom.
struct Disturbance {
    V3 travel, turn, rotor;
};

inline Disturbance disturbance(const AirView &craft, double time, unsigned mountId, double vertical,
                               V3 rates = {}, const HeadMotion &rider = HeadMotion()) {
    bool pilot = mountId == 0;
    double zoom = std::min(1., std::tan(.5 * vertical) * 2.);
    double carry = zoom * (pilot ? 1. : mountId == 4 || mountId == 5 ? .40 : .22);
    double close = 1. / (1. + std::max(0., craft.clearance) / 55.);
    double load = std::tanh(.38 * (craft.load - 1.));
    double transition = HeadMotion::soft(length(rider.shoulder.rate) * 5.);
    double buffet = .85 + .39 * std::abs(load) + .35 * close + .4 * craft.boost + .72 * transition;
    double power = std::clamp(craft.power, 0., 1.);
    double look = drift(.39 * time + .45, 1);
    double seat = drift(.63 * time, 2);
    double lean = pilot ? 0. : std::tanh(3.2 * rates.z - .42 * rates.y);
    double scan = drift(.82 * time + .3, 3);
    double lateral = drift(3.8 * time, 4);
    double heave = drift(4.2 * time + .5, 5);
    double flutter = drift(13.45 * time, 6);
    V3 turn = {
        rad(.85 * seat + .46 * scan - .31 * load) + (.0014 * heave + .0014 * flutter) * buffet,
        rad(.64 * look + .45 * seat + .75 * lean) + (.00105 * lateral - .0006 * flutter) * buffet,
        rad(1.75 * look + .9 * scan + 1.6 * lean) + (.0011 * lateral + .0007 * flutter) * buffet};
    V3 travel{};
    if (pilot) {
        turn += rider.turn.value;
        travel = {-.008 * look + .013 * buffet * lateral, .005 * seat,
                  .006 * scan + .0075 * buffet * heave};
        travel = travel * (zoom / std::sqrt(1. + norm2(travel) / (.030 * .030)));
    }
    double rotor = .00016 * power * std::sin(craft.frontAngle) * zoom;
    return {travel, turn * carry, {rotor, -.54 * rotor, .36 * rotor}};
}

inline void motion(Camera &camera, const AirView &craft, double time, unsigned mountId,
                   V3 rates = {}, const HeadMotion &rider = HeadMotion()) {
    if (!craft.visible) {
        return;
    }
    const auto d = disturbance(craft, time, mountId, camera.verticalFov, rates, rider);
    auto &b = camera.axes;
    auto q = spin(b.world(d.rotor)) * spin(b.world(d.turn));
    b = {q * b.right, q * b.forward, q * b.up};
}

inline Camera mounted(const AirView &craft, double vertical, Rotation correction = {}) {
    const auto &p = craft.pilot;
    auto axes = (correction * p.head * spin(east * mount(Mount::cockpit).pitch)).axes();
    auto body = craft.axes;
    double ty = std::tan(vertical * .5), tx = std::tan(.5 * wide);
    return {craft.centre + body.world(p.onHead(wyvern::eye + corner)),
            {body.world(axes.right), body.world(axes.forward), body.world(axes.up)},
            vertical,
            .029 / std::sqrt(1. + ty * ty + tx * tx)};
}

inline Camera cockpit(AirView &craft, double vertical, const HeadMotion &rider,
                      const RigStabilizer &stable, double time, const Airframe *worn = nullptr) {
    if (worn) {
        double zoom = std::min(1., std::tan(.5 * vertical) / std::tan(.5 * field(16. / 9.)));
        auto sample = wearable::read(*worn, rider, stable, time, zoom, mount(Mount::cockpit).pitch);
        craft.pilot = sample.pilot;
        return mounted(craft, vertical, spin(sample.correction));
    }
    auto d = disturbance(craft, time, 0, vertical, {}, rider);
    craft.pilot = seated::solve(rider, d.travel, d.turn, stable.headTurn());
    auto rotor = spin(craft.pilot.head * d.rotor);
    return mounted(craft, vertical, spin(stable.correction()) * rotor);
}

// A calibration fixture without motion or restraint. Live flight uses
// the seated chain above. Keep the fixture for optical measurements.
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
