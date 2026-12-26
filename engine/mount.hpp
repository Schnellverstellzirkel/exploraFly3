#pragma once
#include "aircraft.hpp"
#include "wyvern.hpp"

namespace fly {
enum class Mount { cockpit, fin, port, starboard };

struct CameraRig {
    V3 position;
    double yaw, pitch, nearPlane;

    Camera camera(const AirView &craft, double verticalFov, double pan = 0, double tilt = 0) const {
        auto body = craft.axes;
        auto lens = orientation(yaw + pan, pitch + tilt);
        return {craft.centre + body.world(position),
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
