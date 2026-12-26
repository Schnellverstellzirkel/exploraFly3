#pragma once
#include "aircraft.hpp"
#include "wyvern.hpp"
#include "sweep.hpp"

namespace fly {
enum class Mount { cockpit, fin, port, starboard };

// Keep the target below the optical axis. Specify the composition as a
// fraction of the view height so it stays consistent across display sizes.
// Rotating the complete frame keeps depth, reflected rays and TAA aligned.
inline Axes followFrame(Axes axes, double verticalFov, bool chase) {
    const double slope = (chase ? .24 : .13) * std::tan(.5 * verticalFov);
    const double x = 1. / std::sqrt(1. + slope * slope);
    return {axes.right, (axes.forward + axes.up * slope) * x, (axes.up - axes.forward * slope) * x};
}

struct CameraRig {
    V3 position;
    double yaw, pitch, nearPlane;

    Camera camera(const AirView &craft, double verticalFov, double pan = 0, double tilt = 0) const {
        auto body = craft.axes;
        // Sweep is right handed about the local vertical. Camera heading
        // is clockwise, so both wing stations subtract this rotation.
        double angle = wyvern::sweptAngle(position, craft.boost);
        auto lens = orientation(yaw + pan - angle, pitch + tilt);
        return {craft.centre + body.world(wyvern::rotatedWing(position, angle)),
                {body.world(lens.right), body.world(lens.forward), body.world(lens.up)},
                verticalFov,
                nearPlane};
    }
};

constexpr CameraRig mount(Mount id) {
    switch (id) {
    case Mount::fin:
        return {wyvern::finCamera, 0, rad(-12), .045};
    case Mount::port:
        return {wyvern::portCamera, rad(90), rad(8), .035};
    case Mount::starboard:
        return {{-wyvern::portCamera.x, wyvern::portCamera.y, wyvern::portCamera.z},
                rad(-90),
                rad(8),
                .035};
    default:
        return {wyvern::eye, 0, rad(-6.5), .035};
    }
}
} // namespace fly
